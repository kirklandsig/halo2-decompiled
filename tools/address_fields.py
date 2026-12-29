"""Infer retail addresses for globals from the last full checker build.

Run python tools/address_fields.py after a full python tools/check.py build.
With no arguments, it reports globals with no known address whose references
in matching functions disagree. Give g_* names to inspect particular globals.
Use --found to print candidate rows for config/globals.csv without editing it.
"""
import argparse
import os
import sys
from collections import Counter

DESCRIPTION = """Prints where the address fields that refer to a global imply it starts in
retail, and which of those disagree. For an object named for no single
address (a struct the sources give a name such as g_frame_storage), a
disagreement in a function whose bytes match can mean our object's layout
or the order of the references differs from retail's there. A field can
also fall inside one global while referring to another."""

sys.dont_write_bytecode = True

import build
import check
import reduced
from global_names import global_address, read_globals
from inventory import read_rows
from linkmap import plain_name
from xbe import FUNCTIONS_CSV, ROOT, Xbe


class Recorder(check.Targets):
    """check.Targets, noting each absolute field that points into a g_* symbol."""

    def __init__(self, identity, image, retail):
        super().__init__(identity, image, retail)
        self.found = []  # (symbol key, implied retail base) of the function being read

    def absolute(self, mine, value, scale=0):
        """Infer a global's 32-bit retail base by subtracting the offset
        of our pointer (mine) into the global from retail's pointer (value).
        Return the usual Targets verdict for the field."""
        symbols = self.identity.linkmap.symbols_at(mine)
        for key in symbol_keys(symbols):
            self.found.append((key, (value - (mine - symbols[0].va)) & 0xFFFFFFFF))
        return super().absolute(mine, value, scale)


def symbol_keys(symbols):
    """(name, our address, object file) of each g_* symbol among those at one
    address. Symbols of the same name at different addresses (statics of two
    files, say) are different objects."""
    keys = {(plain_name(s.name).rpartition('::')[2], s.va, s.object) for s in symbols}
    return sorted(k for k in keys if k[0].startswith('g_'))


def labels(keys):
    """Map each symbol key to a display name. Add the object file to
    distinguish repeated names, then our address if the file also repeats."""
    names = Counter(name for name, _, _ in keys)
    files = Counter((name, obj) for name, _, obj in keys)
    result = {}
    for name, va, obj in keys:
        label = name
        if names[name] > 1:
            label += f' ({obj})' if files[name, obj] == 1 else f' ({obj} at {va:#x})'
        result[name, va, obj] = label
    return result


def summarize(refs):
    """Choose the most frequent implied base among references in matching
    functions. If none match, use all references. The first base wins a tie.
    Each reference is (implied base, function's retail address, bytes match).
    Return the base, the number of agreeing fields across all functions,
    and two lists of disagreements, in matching and other functions."""
    matching = Counter(base for base, _, matches in refs if matches)
    base = (matching or Counter(base for base, _, _ in refs)).most_common(1)[0][0]
    others = [r for r in refs if r[0] != base]
    return (base, len(refs) - len(others),
            [r for r in others if r[2]], [r for r in others if not r[2]])


def found_addresses(refs, table):
    """Return (name, address) pairs in ascending address order.
    The name must identify one symbol in refs, come from a non-library
    object and have no address in table or in the name itself. At least
    one matching function must refer to it, and all such fields must agree."""
    names = Counter(name for name, _, _ in refs)
    found = []
    for (name, _, obj), fields in refs.items():
        bases = {base for base, _, matches in fields if matches}
        if (not reduced.library_object(obj) and names[name] == 1
                and len(bases) == 1 and global_address(name, table) is None):
            found.append((name, bases.pop()))
    return sorted(found, key=lambda f: (f[1], f[0]))


def collect():
    """Group references by symbol key for marked functions found in both
    the inventory and the image. Each entry is (implied retail base,
    function's retail address, whether check_function finds no difference).
    This comparison precedes the checker's final verdict on field targets."""
    map_path = os.path.join(ROOT, 'build', build.MAP_NAME)
    exe_path = os.path.join(ROOT, 'build', build.EXE_NAME)
    if not os.path.exists(map_path) or not os.path.exists(exe_path):
        raise SystemExit('no full build (build/halo2.exe and build/halo2.map): run python tools/check.py first')
    retail_path = check.verified_retail_path()
    ours, retail = reduced.Image.read(map_path, exe_path), Xbe(retail_path)
    rows = read_rows(FUNCTIONS_CSV)
    marked, stubs = build.marked_sources(), build.stub_sources()
    standin_calls = check.StandinCalls(ours.linkmap, ours.image, marked)
    identity = check.Identity(ours.linkmap, rows, marked + stubs, standin_calls)
    recorder = Recorder(identity, ours.image, retail)
    low, high = retail.base, max(s.va + s.vsize for s in retail.sections)
    refs = {}
    for marker in marked:
        row, symbol = rows.get(marker.retail), check.resolve(ours.linkmap, marker, standin_calls)
        if row is None or symbol is None:
            continue
        start, end = ours.linkmap.extent(symbol)
        theirs = retail.read(marker.retail, int(row['size']))
        # A four-byte address field can start three bytes before the function and overlap it.
        window = (start - 3, end)
        code = ours.image.read(start, end - start)
        absolute = reduced.fields_within(ours.absolute, *window)
        relative = reduced.fields_within(ours.relative, *window)
        first_difference = check.check_function(
            code, start, theirs, marker.retail, absolute, relative, low, high, identity)[1]
        recorder.found = []
        check.function_targets(code, start, theirs, marker.retail, absolute, relative, recorder)
        for key, base in recorder.found:
            refs.setdefault(key, []).append((base, marker.retail, first_difference is None))
    return refs


def main():
    ap = argparse.ArgumentParser(description=DESCRIPTION)
    ap.add_argument('names', nargs='*', help='g_* symbols (default: those without a known address, with a disagreement in a matching function)')
    ap.add_argument('--found', action='store_true', help='print a config/globals.csv row for each symbol whose address is found')
    args = ap.parse_args()
    refs = collect()
    table = read_globals()
    if args.found:
        for name, base in found_addresses(refs, table):
            print(f'{base:08x},{name},')
        return
    found = {name for name, _, _ in refs}
    for name in args.names:
        if name not in found:
            print(f'{name}: no address field of a marked function points into it')
    label = labels(refs)
    for key in sorted(refs):
        name = key[0]
        if args.names and name not in args.names:
            continue
        base, agree, matching_diffs, other_diffs = summarize(refs[key])
        if not args.names and (not matching_diffs or global_address(name, table) is not None):
            continue
        print(f'{label[key]}: {len(refs[key])} fields, {agree} agree on {base:#x}, '
              f'{len(matching_diffs) + len(other_diffs)} disagree ({len(matching_diffs)} in matching functions)')
        for (implied, function, _), count in Counter(matching_diffs).items():
            print(f'    {function:#x} implies {implied:#x}' + (f' ({count} fields)' if count > 1 else ''))


if __name__ == '__main__':
    main()
