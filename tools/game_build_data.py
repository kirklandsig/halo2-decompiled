"""Compare the linked game globals and pointer targets with retail.

GameData.write_report writes game_build.py's --data table and returns the summary.
"""
import bisect
import csv
import re
from collections import Counter, defaultdict
from typing import NamedTuple

from global_names import global_address
from linkmap import SCALAR, SCALAR_SIZES, STRING_LITERAL, decode_number, plain_name

ADDRESSED_FUNCTION = re.compile(r'function_([0-9a-fA-F]{5,8})')
# MSVC encodes a reference variable with storage class 0-4, reference
# type A and qualifier A-D.
REFERENCE = re.compile(r'@@[0-4]A[A-D]')
DATA_LIMIT = 0x4000  # maximum extent to attribute to one name when the map omits local objects


class PointerResult(NamedTuple):
    method: str
    verdict: str


def compare_global(ours, theirs, pointers):
    """Return the starting-value verdict and the number of unequal non-pointer bytes.

    pointers maps byte offsets to PointerResults. Skip four bytes per pointer.
    A wrong named target makes the global differ. A content match alone
    cannot establish that the pointer reaches the right object.
    """
    masked = {i for offset in pointers for i in range(offset, offset + 4)}
    differences = sum(a != b for i, (a, b) in enumerate(zip(ours, theirs, strict=True)) if i not in masked)
    if differences or PointerResult('name', 'wrong') in pointers.values():
        return ('zero' if not pointers and not any(ours) else 'differs'), differences
    if any(p.method != 'name' for p in pointers.values()):
        return 'pointer unverified', differences
    return 'same', differences


def pointer_counts(pointers):
    """Return verdict counts by name and by content, plus details for all but correct named pointers."""
    named, by_content = Counter(), Counter()
    details = []
    for offset, p in pointers.items():
        group = named if p.method == 'name' else by_content
        group[p.verdict] += 1
        if p.method != 'name' or p.verdict == 'wrong':
            details.append(f'+{offset:#x} {p.method} {p.verdict}')
    return named, by_content, details


def section_bytes_left(image, address):
    for s in image.sections:
        if s.va <= address < s.va + s.vsize:
            return s.va + s.vsize - address
    return 0


class GameData:
    """Match symbols in the linked image and its map to addresses in the retail XBE.

    functions holds retail function starts from the inventory. markers gives
    the source names and retail addresses from build.marked_sources().
    names maps global names to retail addresses from read_globals().
    """

    def __init__(self, image, linkmap, retail, functions, markers, names):
        self.image, self.linkmap, self.retail = image, linkmap, retail
        self.functions = functions
        self.fixups = sorted(image.fixups)
        self.globals = []
        self.addresses = {}
        marked = defaultdict(set)
        for m in markers:
            marked[m.name].add(m.retail)
        boundaries = set(functions) | set(names.values())
        for s in linkmap.symbols:
            name = plain_name(s.name)
            short = name.rpartition('::')[2]
            address = None if s.function else global_address(short, names)
            if address is not None:
                self.globals.append((address, s))
                if REFERENCE.search(s.name):
                    continue  # the map names a reference's storage, not the object it aliases
                boundaries.add(address)
                self.addresses[s.name] = address
            elif m := ADDRESSED_FUNCTION.fullmatch(short):
                self.addresses[s.name] = int(m[1], 16)
            elif s.function and len(marked.get(name, ())) == 1:
                self.addresses[s.name] = next(iter(marked[name]))
        self.boundaries = sorted(boundaries)

    def extent(self, address):
        """Distance to the next known retail start, if there is one."""
        i = bisect.bisect_right(self.boundaries, address)
        return self.boundaries[i] - address if i < len(self.boundaries) else None

    def vtable(self, symbol, offset, expected):
        """Compare consecutive relocated slots against the retail table at expected - offset.

        A slot can match any function the linker folded into the same body.
        A slot with no known retail address leaves the table unverified
        unless another slot proves it wrong.
        """
        start, end = self.linkmap.extent(symbol)
        size = 0
        while start + size + 4 <= end and start + size in self.image.fixups:
            size += 4
        base = expected - offset
        available = section_bytes_left(self.retail, base)
        if offset >= size or min(available, section_bytes_left(self.image, start)) < size:
            return PointerResult('unknown', 'unverified')
        ours, theirs = self.image.read(start, size), self.retail.read(base, size)
        all_slots_resolved = True
        for pos in range(0, size, 4):
            target = int.from_bytes(ours[pos:pos + 4], 'little')
            value = int.from_bytes(theirs[pos:pos + 4], 'little')
            candidates = {self.addresses[s.name] for s in self.linkmap.symbols_at(target)
                          if s.va == target and s.name in self.addresses}
            if candidates and value not in candidates:
                return PointerResult('vtable', 'wrong')
            if not candidates:
                all_slots_resolved = False
        if not all_slots_resolved:
            return PointerResult('vtable', 'unverified')
        # Adjacent retail tables can run together. Record the next word separately from the slots compared.
        if available >= size + 4 and int.from_bytes(self.retail.read(base + size, 4), 'little') in self.functions:
            return PointerResult('vtable followed by function', 'right')
        return PointerResult('vtable', 'right')

    def pointer(self, target, expected):
        """Place the linked address by name and offset, or compare a string literal or vtable by content.
        Return an unverified result if neither check applies."""
        symbols = self.linkmap.symbols_at(target)
        candidates = set()
        for s in symbols:
            base = self.addresses.get(s.name)
            if base is not None:
                offset = target - s.va
                limit = self.extent(base)
                if limit is None or offset < limit:
                    candidates.add(base + offset)
        if candidates:
            return PointerResult('name', 'right' if expected in candidates else 'wrong')
        for s in symbols:
            offset = target - s.va
            m = STRING_LITERAL.match(s.name)
            if m and offset < (size := decode_number(m[1])):
                # The decorated length includes the terminator of a narrow or wide literal.
                base = expected - offset
                if min(section_bytes_left(self.image, s.va), section_bytes_left(self.retail, base)) >= size:
                    equal = self.image.read(s.va, size) == self.retail.read(base, size)
                    return PointerResult('string', 'right' if equal else 'wrong')
            if s.name.startswith('??_7'):
                return self.vtable(s, offset, expected)
        return PointerResult('unknown', 'unverified')

    def compare(self, address, symbol):
        """Compare the linked symbol with the global at retail address.

        Return the verdict, bytes examined, unequal non-pointer bytes and
        pointer results keyed by byte offset within the global.
        """
        start, end = self.linkmap.extent(symbol)
        available = min(section_bytes_left(self.image, start), section_bytes_left(self.retail, address))
        if not available:
            return 'unreadable', 0, 0, {}
        size = min(end - start, self.extent(address) or DATA_LIMIT, DATA_LIMIT, available)
        if m := SCALAR.search(symbol.name):
            size = min(size, SCALAR_SIZES[m[1]])
        if size <= 0:
            return 'no extent', 0, 0, {}
        ours, theirs = self.image.read(start, size), self.retail.read(address, size)
        pointers = {}
        lo = bisect.bisect_left(self.fixups, start)
        hi = bisect.bisect_right(self.fixups, start + size - 4)
        for field in self.fixups[lo:hi]:
            offset = field - start
            target = int.from_bytes(ours[offset:offset + 4], 'little')
            expected = int.from_bytes(theirs[offset:offset + 4], 'little')
            pointers[offset] = self.pointer(target, expected)
        kind, differences = compare_global(ours, theirs, pointers)
        return kind, size, differences, pointers

    def write_report(self, path):
        """Write every linked copy to the TSV and return the summary.

        Only the first non-reference copy at each retail address contributes
        to the comparison totals. References count as skipped.
        """
        counts, sizes, all_pointers, content = Counter(), Counter(), Counter(), Counter()
        wrong_globals, content_wrong = set(), set()
        extra_copies = 0
        seen = set()
        kinds = ('same', 'differs', 'zero', 'pointer unverified')
        with open(path, 'w', newline='', encoding='utf-8') as f:
            out = csv.writer(f, delimiter='\t', lineterminator='\n')
            out.writerow(('retail', 'name', 'linked', 'object', 'extra copy', 'starting value', 'bytes', 'unequal bytes',
                          'named right', 'named wrong', 'content right', 'content wrong', 'content unverified',
                          'pointer details (offset, method, verdict)'))
            for address, s in sorted(self.globals, key=lambda item: item[0]):
                extra = False
                if REFERENCE.search(s.name):
                    kind, size, differences, pointers = 'reference', 0, 0, {}
                else:
                    extra = address in seen
                    seen.add(address)
                    kind, size, differences, pointers = self.compare(address, s)
                named, by_content, details = pointer_counts(pointers)
                out.writerow((hex(address), plain_name(s.name), hex(s.va), s.object, int(extra), kind, size, differences,
                              named['right'], named['wrong'], by_content['right'], by_content['wrong'],
                              by_content['unverified'], ', '.join(details)))
                if extra:
                    extra_copies += 1
                    continue
                counts[kind] += 1
                sizes[kind] += size
                content.update(by_content)
                all_pointers.update(named)
                all_pointers.update(by_content)
                if by_content['wrong']:
                    content_wrong.add(address)
                if named['wrong'] or by_content['wrong']:
                    wrong_globals.add(address)
        compared = sum(counts[k] for k in kinds)
        groups = ', '.join(f'{k}={counts[k]} ({sizes[k]} B)' for k in kinds)

        def totals(group, holders):
            addresses = ', '.join(map(hex, sorted(holders)))
            return (f"{sum(group.values())} checked, {group['right']} right, {group['wrong']} wrong, "
                    f"{group['unverified']} unverified, wrong globals=[{addresses}]")

        return (f'game data: {compared} globals, {groups}, skipped={sum(counts.values()) - compared}, '
                f'extra copies={extra_copies} | pointers: {totals(all_pointers, wrong_globals)} | '
                f'by content: {totals(content, content_wrong)}')
