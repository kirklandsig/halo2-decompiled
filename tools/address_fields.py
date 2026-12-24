"""Prints where the address fields that refer to a global imply it starts in
retail, and which of those disagree. For an object named for no single
address (a struct the sources give a name such as g_frame_storage), a
disagreement in a function whose bytes match means our object's layout, or
the order of the references, differs from retail's there.

Each field of a marked function that points into one of our g_* symbols at
some offset implies the base retail's value less that offset. The base most
fields imply (those in functions whose bytes match, if any) is taken as the
object's; the rest disagree. In a function whose bytes differ, our fields need
not line up with retail's, so those are counted apart and mean nothing on
their own.

The map gives no sizes and leaves static data unnamed, so a symbol can seem to
run on over what follows it: a reference there, or a pointer just past an
object's end, shows as a disagreement though nothing is wrong. Read a line
against retail before acting on it, above all in the listing of every symbol.

Reads the retail XBE (orig/default.xbe or RETAIL_XBE) and the last full build
(build/halo2.exe and build/halo2.map); writes nothing.

    python tools/address_fields.py [g_name ...]

Without names it lists every g_* symbol with a disagreement in a matching
function, leaving out those whose address config/globals.csv or their own name
(g_<hex>) gives: check.py already verifies their fields against that address.

    python tools/address_fields.py --found

prints a config/globals.csv row for each g_* symbol without an address whose
matching functions all imply the same one."""
import argparse
import os
import sys
from collections import Counter

sys.dont_write_bytecode = True

import build
import check
import reduced
from global_names import global_address, read_globals
from inventory import check_retail, read_rows
from linkmap import plain_name
from xbe import FUNCTIONS_CSV, ROOT, Xbe, retail_xbe_path


class Recorder(check.Targets):
    """check.Targets, noting each absolute field that points into a g_* symbol."""

    def __init__(self, identity, image, retail):
        super().__init__(identity, image, retail)
        self.found = []  # (symbol key, implied retail base) of the function being read

    def absolute(self, mine, value, scale=0):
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
    """{key: what to call it}: the name, followed by the object file when other
    keys share the name, and by our address when the file does not tell them
    apart either."""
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
    """refs: (implied base, function's retail address, whether its bytes match)
    of one object. Returns (the base, fields that agree, the disagreeing refs
    in matching functions, those in the others)."""
    matching = Counter(base for base, _, matches in refs if matches)
    base = (matching or Counter(base for base, _, _ in refs)).most_common(1)[0][0]
    others = [r for r in refs if r[0] != base]
    return (base, len(refs) - len(others),
            [r for r in others if r[2]], [r for r in others if not r[2]])


def found_addresses(refs, table):
    """[(name, address)], lowest first, of the symbols no address is known of,
    which one name stands for, which no library's object defines and whose
    fields in matching functions all imply the same address."""
    names = Counter(name for name, _, _ in refs)
    found = []
    for (name, _, obj), fields in refs.items():
        bases = {base for base, _, matches in fields if matches}
        if not reduced.library_object(obj) and names[name] == 1 and len(bases) == 1 and global_address(name, table) is None:
            found.append((name, bases.pop()))
    return sorted(found, key=lambda f: (f[1], f[0]))


def collect():
    """{symbol key: [(implied base, function, matches), ...]} over every marked function."""
    map_path = os.path.join(ROOT, 'build', build.MAP_NAME)
    exe_path = os.path.join(ROOT, 'build', build.EXE_NAME)
    if not os.path.exists(map_path) or not os.path.exists(exe_path):
        raise SystemExit('no full build (build/halo2.exe and build/halo2.map): run python tools/check.py first')
    retail_path = retail_xbe_path()
    if not os.path.exists(retail_path):
        raise SystemExit(f'retail XBE not found at {retail_path}: put it at orig/default.xbe or set RETAIL_XBE')
    check_retail(retail_path)
    ours, retail = reduced.Image.read(map_path, exe_path), Xbe(retail_path)
    rows = read_rows(FUNCTIONS_CSV)
    marked, stubs = build.marked_sources(), build.stub_sources()
    standin_calls = check.StandinCalls(ours.linkmap, ours.image, marked)
    identity = check.Identity(ours.linkmap, rows, marked + stubs, standin_calls)
    recorder = Recorder(identity, ours.image, retail)
    low, high = retail.base, max(s.va + s.vsize for s in retail.sections)
    refs = {}
    for m in marked:
        row, symbol = rows.get(m.retail), check.resolve(ours.linkmap, m, standin_calls)
        if row is None or symbol is None:
            continue
        start, end = ours.linkmap.extent(symbol)
        theirs = retail.read(m.retail, int(row['size']))
        window = (start - 3, end)
        code = ours.image.read(start, end - start)
        absolute = check._within(ours.absolute, *window)
        relative = check._within(ours.relative, *window)
        first = check.check_function(code, start, theirs, m.retail, absolute, relative, low, high, identity)[1]
        recorder.found = []
        check.function_targets(code, start, theirs, m.retail, absolute, relative, recorder)
        for key, base in recorder.found:
            refs.setdefault(key, []).append((base, m.retail, first is None))
    return refs


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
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
        base, agree, matching, others = summarize(refs[key])
        if not args.names and (not matching or global_address(name, table) is not None):
            continue
        print(f'{label[key]}: {len(refs[key])} fields, {agree} agree on {base:#x}, '
              f'{len(matching) + len(others)} disagree ({len(matching)} in matching functions)')
        for (implied, function, _), count in Counter(matching).items():
            print(f'    {function:#x} implies {implied:#x}' + (f' ({count} fields)' if count > 1 else ''))


if __name__ == '__main__':
    main()
