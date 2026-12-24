"""Lists the functions whose bodies retail may have expanded inline inside a
target function, from the retail bytes alone.

Link-time code generation inlines small functions into their callers, and a
caller's retail code then holds the callee's work with no call to it. A
decompiled caller that spells that work out by hand matches nowhere near
as well as one that calls the function, when the function exists; and a
caller whose own text calls it in a file built with /Ob1 cannot match at all.
This tool points at such callees.

Each game function's retail code is reduced to features that name what it
touches: the displacements it reads and writes through a pointer (4 and up,
not on the stack), the globals it addresses, the constants it uses (3 and
up), and the functions it calls directly. A feature that many functions have
says little, so each weighs log(N / n), N game functions of which n have it,
and features more than one function in twenty has are left out. For the
target, every other game function F is scored by the weight of F's features
found in the target's code, as a share of all of F's (its coverage), times
log(1 + F's total weight), so that a function with few distinctive features
does not rank high on one shared constant. Functions the target calls in
retail, and those its source already calls by name (function_<va>), are left
out: they were not expanded there.

A coverage near 1 says the target holds all of F's distinctive work; the
features listed as missing are often F's arms that the target's constant
arguments kill. A sibling that works on the same globals or structure ranks
high too, so read the listing (tools/disasm.py) before acting on a line.

    python tools/retail_inlines.py <va> [--top N] [--min-features N] [--max-size BYTES]
"""
import argparse
import math
import os
import re
from collections import Counter

from capstone import CS_ARCH_X86, CS_MODE_32, Cs

import build
from inventory import read_rows
from xbe import FUNCTIONS_CSV, ROOT, Xbe, retail_xbe_path

COMMON = 0.05  # a feature more than this share of game functions have is left out
MEMORY = re.compile(r'\[(.*)\]')
REGISTER = re.compile(r'e[a-ds][xip]|e[sd]i|ebp|esp')
NUMBER = re.compile(r'[+-]?0x[0-9a-f]+|[+-]?\b\d+\b')
CONSTANT = re.compile(r'-?0x[0-9a-f]+|-?\d+')
PLACEHOLDER = re.compile(r'function_([0-9a-f]{4,8})')


def features(md, code, va):
    """Counter of the features of the code at va: 'call <va>', 'field <offset>',
    'global <va>' and 'constant <value>'."""
    out = Counter()
    for ins in md.disasm(code, va):
        mnemonic, operands = ins.mnemonic, ins.op_str
        if mnemonic == 'call':
            if CONSTANT.fullmatch(operands):
                out[f'call {int(operands, 0):#x}'] += 1
            continue
        if mnemonic == 'push' and CONSTANT.fullmatch(operands):
            value = int(operands, 0) & 0xFFFFFFFF
            if 3 <= value < 0xFFFFFF00:
                out[f'constant {value:#x}'] += 1
            continue
        if mnemonic.startswith('j') or mnemonic in ('push', 'pop', 'ret', 'nop', 'int3'):
            continue
        for operand in re.split(r',(?![^\[]*\])', operands):
            operand = operand.strip()
            m = MEMORY.search(operand)
            if m:
                inner = m.group(1).replace(' ', '')
                registers = REGISTER.findall(inner)
                # the displacement: the numbers that are not a scale factor
                offset = sum(int(n, 0) for n in NUMBER.findall(re.sub(r'\*\d+', '', inner))) & 0xFFFFFFFF
                if not registers:
                    out[f'global {offset:#x}'] += 1
                elif not (registers == ['esp'] or registers == ['ebp']) and 4 <= offset < 0x80000000:
                    out[f'field {offset:#x}'] += 1
            elif CONSTANT.fullmatch(operand):
                value = int(operand, 0) & 0xFFFFFFFF
                stack = mnemonic in ('add', 'sub') and 'esp' in operands
                if not stack and (0x40 < value if mnemonic in ('add', 'sub') else 3 <= value) and value < 0xFFFFFF00:
                    out[f'constant {value:#x}'] += 1
    return out


def game_features(rows, retail):
    """{va: Counter of features} of every game function in rows."""
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    out = {}
    for va, row in rows.items():
        if row.get('owner') == 'game' and int(row['size']):
            try:
                out[va] = features(md, retail.read(va, int(row['size'])), va)
            except (ValueError, IndexError):
                pass
    return out


def named_callees(row, va, root=ROOT):
    """The functions the target's source calls: those that carry a marker, by the name below it, and any function_<va>."""
    source = row.get('source')
    if not source or not os.path.exists(os.path.join(root, source)):
        return set()
    with open(os.path.join(root, source), encoding='utf-8', errors='replace') as f:
        text = f.read()
    at = re.search(r'//\s*@retail\s+%#x\b' % va, text, re.I)
    if not at:
        return set()
    end = text.find('\n}', at.end())
    names = {m.name.rpartition('::')[2]: m.retail for m in build.marked_sources(root)}
    called = set(re.findall(r'\b([A-Za-z_]\w*)\s*\(', text[at.end():end]))
    return {names[n] for n in called if n in names} | {int(m.group(1), 16) for m in map(PLACEHOLDER.fullmatch, called) if m}


def rank(va, rows, found, min_features=4, max_size=1200):
    """[(score, coverage, total weight, F's va, features found, features missing)]
    for every game function F other than va, best first (see the module
    docstring)."""
    count = len(found)
    frequency = Counter(k for f in found.values() for k in f)
    target = found[va]
    calls = {int(c, 16) for c in rows[va].get('calls', '').split()}
    left_out = calls | named_callees(rows[va], va) | {va}
    out = []
    for other, f in found.items():
        size = int(rows[other]['size'])
        if other in left_out or not 16 <= size <= max_size:
            continue
        rare = [k for k in f if frequency[k] <= count * COMMON]
        if len(rare) < min_features:
            continue
        weight = {k: math.log(count / frequency[k]) for k in rare}
        total = sum(weight.values())
        hit = sorted(k for k in rare if k in target)
        coverage = sum(weight[k] for k in hit) / total
        out.append((coverage * math.log(1 + total), coverage, total, other, hit,
                    sorted(set(rare) - set(hit))))
    out.sort(key=lambda r: (-r[0], r[3]))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('address', help='retail address of the target function')
    ap.add_argument('--top', type=int, default=20, help='lines to print (default 20)')
    ap.add_argument('--min-features', type=int, default=4,
                    help='leave out functions with fewer distinctive features (default 4)')
    ap.add_argument('--max-size', type=int, default=1200, help='leave out functions larger than this (bytes)')
    args = ap.parse_args()
    va = int(args.address, 16)
    rows = read_rows(FUNCTIONS_CSV)
    if rows.get(va, {}).get('owner') != 'game':
        raise SystemExit(f'{va:#x} is not a game function in config/functions.csv')
    path = retail_xbe_path()
    if not os.path.exists(path):
        raise SystemExit(f'retail XBE not found at {path}')
    found = game_features(rows, Xbe(path))
    print(f'{va:#x}: {sum(found[va].values())} features; candidates by score (coverage x log(1 + weight)):')
    ranked = rank(va, rows, found, args.min_features, args.max_size)
    for score, coverage, total, other, hit, missing in ranked[:args.top]:
        row = rows[other]
        print(f'{score:6.2f}  coverage {coverage:.2f}  weight {total:5.1f}  {other:#08x} {int(row["size"]):5d} B '
              f'{row.get("status") or "-":8} {row.get("source") or "-"}')
        print('        found: ' + ', '.join(hit)[:150])
        if missing:
            print('        missing: ' + ', '.join(missing)[:150])


if __name__ == '__main__':
    main()
