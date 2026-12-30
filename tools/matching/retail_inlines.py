"""Rank functions that may have been inlined into a retail caller.

Run python tools/matching/retail_inlines.py VA to print candidates ranked
by shared constants, displacements, globals and calls. VA is the caller's
hexadecimal retail address. Check the candidates against the caller's
disassembly with python tools/disasm.py VA.
"""
import argparse
import math
import os
import re
import sys
from collections import Counter
from pathlib import Path

from capstone import CS_ARCH_X86, CS_MODE_32, Cs

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import build
from inventory import read_rows
from xbe import FUNCTIONS_CSV, ROOT, Xbe, retail_xbe_path

DESCRIPTION = """List functions the compiler may have inlined into the caller,
ranked by shared constants, field offsets, globals and calls. The scan needs
the retail XBE (RETAIL_XBE) but no SDK."""

COMMON = 0.05  # Ignore features that occur in more than 5% of the functions scanned.
MEMORY = re.compile(r'\[(.*)\]')
REGISTER = re.compile(r'e[a-d]x|e[sd]i|ebp|esp')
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
        # Treat immediates as unsigned 32-bit values. Ignore 0 through 2
        # and the encodings of -256 through -1 as weak evidence of a match.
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
                # In [ecx + eax*4 + 0x20], the displacement is 0x20.
                # Keep field offsets of at least four bytes with the sign bit clear.
                offset = sum(int(n, 0) for n in NUMBER.findall(
                    re.sub(r'\*\d+', '', inner))) & 0xFFFFFFFF
                if not registers:
                    out[f'global {offset:#x}'] += 1
                elif not (registers == ['esp'] or registers == ['ebp']) and 4 <= offset < 0x80000000:
                    out[f'field {offset:#x}'] += 1
            elif CONSTANT.fullmatch(operand):
                value = int(operand, 0) & 0xFFFFFFFF
                stack = mnemonic in ('add', 'sub') and 'esp' in operands
                # Ignore stack adjustments and raise the minimum to 65 for add and sub.
                if not stack and (0x40 < value if mnemonic in ('add', 'sub')
                                  else 3 <= value) and value < 0xFFFFFF00:
                    out[f'constant {value:#x}'] += 1
    return out


def game_features(rows, retail):
    """Map retail addresses to feature counts for game functions in rows.
    Skip zero-sized functions and those whose bytes cannot be read."""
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
    """Estimate the set of callee addresses from the source named in row.
    Look for names followed by '(' after va's marker. Match the unqualified
    names of marked functions and decode function_<va> placeholders."""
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
    return {names[n] for n in called if n in names} | {
        int(m.group(1), 16) for m in map(PLACEHOLDER.fullmatch, called) if m}


def rank(va, rows, found, min_features=4, max_size=1200):
    """Rank candidates in game_features' result, excluding va and its known
    callees. Keep functions of 16 to max_size bytes with at least min_features
    distinct rare features.

    Each feature counts once per function. Rarer features carry more weight.
    Coverage is the fraction of a candidate's weight also present in va.
    Return (score, coverage, total weight, candidate VA, shared features,
    missing features) tuples, highest score first."""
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
    ap = argparse.ArgumentParser(description=DESCRIPTION,
                                 epilog='For example, run python3 tools/matching/retail_inlines.py 0x123d80 --top 5')
    ap.add_argument('address', help='hexadecimal caller address from config/functions.csv')
    ap.add_argument('--top', type=int, default=20, help='candidates to print (default 20)')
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
