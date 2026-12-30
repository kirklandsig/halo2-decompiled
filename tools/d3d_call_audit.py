"""Find suspect D3D8 call targets in otherwise matched game functions.

Run python tools/d3d_call_audit.py after a full check. Prints calls whose
retail target uniquely matches a different linked body after masking fixups.
"""
import argparse
import json
import os
from bisect import bisect_left, bisect_right
from collections import defaultdict
from pathlib import Path

import build
import check
from functions import body_calls
from inventory import check_retail, read_rows
from reduced import Image, fields_within, overlapping_fields
from source_tree import ROOT
from xbe import Xbe


MIN_FIXED = 32  # minimum number of unmasked bytes required to identify a linked body


def candidates(image, sizes):
    """Body and offsets to ignore, grouped by retail length and linked address."""
    grouped = defaultdict(dict)
    sizes = sorted(sizes)
    for sym in image.linkmap.symbols:
        if not sym.function:
            continue
        start, end = image.linkmap.extent(sym)
        body = image.image.read(start, end - start)
        # The map extent includes trailing INT3 padding (0xCC). A function
        # can also end in 0xCC, so try every requested length between the
        # stripped and unstripped lengths, inclusive.
        for n in sizes[bisect_left(sizes, len(body.rstrip(b'\xcc'))):bisect_right(sizes, len(body))]:
            absolute, relative = overlapping_fields(image, start, start + n)
            fixups = relative + absolute
            mask = check.masked_offsets(start, n, fixups)
            mask.update(check.straddling_offsets(start, n, fixups))
            grouped[n][start] = (body[:n], mask)
    return grouped


def unique_target(retail_body, bodies):
    """Return the sole matching linked address, or None if the match is
    ambiguous or has fewer than MIN_FIXED unmasked bytes. Folded symbols
    share one address. Even a second match below the threshold rules it out."""
    found = None
    for address, (body, mask) in bodies.items():
        if check.compare(body, retail_body, mask) is None:
            if found is not None or len(body) - len(mask) < MIN_FIXED:
                return None
            found = address
    return found


def call_sites(image, retail, rows, markers, report):
    """Yield (retail caller address, opcode offset, linked callee address,
    retail callee address) for direct D3D8 calls reachable in both versions
    of a matched game function."""
    standins = check.StandinCalls(image.linkmap, image.image, markers)
    for marker in markers:
        va = marker.retail
        row = rows[va]
        if row['owner'] != 'game' or report.get(f'{va:08x}', {}).get('status') != 'matched':
            continue
        sym = check.resolve(image.linkmap, marker, standins)
        if sym is None:
            continue
        size = int(row['size'])
        start, end = image.linkmap.extent(sym)
        if end - start < size:
            continue
        theirs = retail.read(va, size)
        ours = check.extract(image.image.read(start, end - start), theirs)
        if len(ours) != size:
            continue
        possible = []
        relative = fields_within(image.relative, start, start + size)
        for field in relative:
            if not start < field <= start + size - 4:
                continue
            k = field - start
            if ours[k - 1] != 0xe8 or theirs[k - 1] != 0xe8:
                continue
            linked, target = check.relative_targets(ours, start, theirs, va, k)
            if rows.get(target, {}).get('owner') == 'xdk:d3d8':
                possible.append((k - 1, linked, target))
        if possible:
            # A stale report can still label a changed caller "matched".
            fixups = relative + fields_within(image.absolute, start, start + size)
            if check.compare(ours, theirs, check.masked_offsets(start, size, fixups)) is not None:
                continue
            # Check the real instruction boundary. A fixup preceded by byte
            # E8 inside an immediate or an inline table is not a CALL.
            retail_calls = body_calls(theirs, va)
            linked_calls = body_calls(ours, start)
            for offset, linked, target in possible:
                if (offset, target) in retail_calls and (offset, linked) in linked_calls:
                    yield va, offset, linked, target


def audit(image, retail, rows, markers, report):
    """Print calls whose linked callee differs from the unique body inferred
    from retail. Count other source files that call the inferred body for
    the same retail target. A suspect call needs no corroborating file."""
    sites = list(call_sites(image, retail, rows, markers, report))
    targets = {target for _, _, _, target in sites}
    bodies = candidates(image, {int(rows[t]['size']) for t in targets})
    inferred = {}
    for t in targets:
        n = int(rows[t]['size'])
        inferred[t] = unique_target(retail.read(t, n), bodies[n])

    def names(address):
        symbols = [s.name for s in image.linkmap.symbols_at(address) if s.va == address and s.function]
        return ' / '.join(sorted(set(symbols))) or f'{address:#x}'

    witnesses = defaultdict(set)
    for va, _, linked, target in sites:
        if linked == inferred[target]:
            witnesses[target].add(rows[va]['source'])
    compared = flagged = 0
    for va, offset, linked, target in sorted(sites):
        expected = inferred[target]
        if expected is None:
            continue
        compared += 1
        if linked != expected:
            others = len(witnesses[target] - {rows[va]['source']})
            flagged += 1
            print(f"{rows[va]['source']} {va:#x} call at {va + offset:#x}: "
                  f"built {names(linked)}; retail {target:#x} resembles {names(expected)} "
                  f"(corroborating source files: {others})")
    print(f'{len(sites)} direct D3D8 call sites; {compared} comparable; {flagged} suspect')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--root', type=Path, default=Path(ROOT), help='checkout with its full build')
    parser.add_argument('--xbe', type=Path, help='retail executable (default RETAIL_XBE or orig/default.xbe)')
    args = parser.parse_args()
    path = args.xbe or os.environ.get('RETAIL_XBE') or args.root / 'orig/default.xbe'
    try:
        check_retail(path)
        root = args.root.resolve()
        image = Image.read(root / 'build/halo2.map', root / 'build/halo2.exe')
        rows = read_rows(root / 'config/functions.csv')
        report = json.loads((root / 'build/report.json').read_bytes())
        audit(image, Xbe(path), rows, build.marked_sources(root), report)
    except (OSError, ValueError) as error:
        parser.exit(1, f'{parser.prog}: {error}\n')


if __name__ == '__main__':
    main()
