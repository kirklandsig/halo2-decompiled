"""Probe register allocation by changing the stack frame of one function.

Run python tools/matching/frame_probe.py VA [--widths] [--dry-run] with
a hexadecimal retail address. The probe adds unused locals and runs
check.py on a reduced image. --widths also changes existing local types.
--dry-run lists the probes without scoring them.

The probe restores the clean source after each check unless interrupted
by a hard kill. With --full, the checker also updates the inventory.
"""
import argparse
import os
import re
import sys
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory import read_rows
from matching import probes
from reduced import find_body
from xbe import FUNCTIONS_CSV, ROOT

DESCRIPTION = """See how adding unused local variables affects a function's match
with the original. Print the original score and rank the variants by score.
The probe temporarily edits a clean source file and needs the Xbox SDK (XDK_DIR)
and retail XBE (RETAIL_XBE) unless you use --dry-run."""

DEFAULT_DECLS = (
    ('4 bytes', 'byte probe[4];'),
    ('8 bytes', 'byte probe[8];'),
    ('12 bytes', 'byte probe[12];'),
    ('16 bytes', 'byte probe[16];'),
    ('32 bytes', 'byte probe[32];'),
    ('long', 'long probe;'),
)

# Match a simple declaration at the start of a line, at any nesting depth.
DECL = re.compile(r'(?m)^(?P<indent>[ \t]*)(?P<qual>(?:(?:const|volatile)[ \t]+)*)'
                  r'(?P<type>long|dword|int|short|word|bool|byte|char)'
                  r'(?P<rest>[ \t]+\w+[ \t]*(?:=[^;\n]*)?;)')
NARROW = {'long': 'short', 'dword': 'word', 'int': 'short', 'short': 'byte', 'word': 'byte'}
WIDEN = {'short': 'long', 'word': 'dword', 'byte': 'short', 'char': 'short', 'bool': 'long'}


def parse_result(output):
    """Take the first checker result for this single-function probe."""
    return next((result for _, result in probes.result_lines(output)), None)


def dead_probes(text, va, decls=DEFAULT_DECLS):
    """[(label, text)] with each declaration inserted at the top of the body."""
    start, _ = find_body(text, va)
    return [(label, text[:start] + '\n\t' + decl + text[start:]) for label, decl in decls]


def width_probes(text, va, lines=30):
    """Return (label, source text) pairs with one local narrowed or widened.
    Consider declarations up to lines newlines after the opening brace.
    Changing a type can change the function's behavior."""
    start, end = find_body(text, va)
    body = text[start:end]
    out = []
    for m in DECL.finditer(body):
        if body.count('\n', 0, m.start()) > lines:
            continue
        kind = m.group('type')
        for direction, table in (('narrow', NARROW), ('widen', WIDEN)):
            if kind in table:
                replacement = table[kind]
                changed = body[:m.start('type')] + replacement + body[m.end('type'):]
                out.append((f'{direction} {kind} -> {replacement}: {m.group(0).strip()}',
                            text[:start] + changed + text[end:]))
    return out


def probe(path, va, variants, full, timeout, stream=sys.stdout):
    """Check each (label, source text) variant at va and restore path after each.
    Return each label paired with (status, score) or a failure message."""
    original = probes.read_source(path)
    rows = []
    for label, text in variants:
        with probes.restore_source(path, original):
            probes.write_source(path, text)
            output = probes.run_check([va], full, timeout)
            result = parse_result(output or '')
            if result is None:
                message = probes.failure(output, 110)
                rows.append((label, message))
            else:
                rows.append((label, result))
                message = f'{result[0]} {result[1]}'
            probes.progress(stream, label, message)
    return rows


def main():
    ap = argparse.ArgumentParser(description=DESCRIPTION,
                                 epilog='For example, run python3 tools/matching/frame_probe.py 0x123d80 --dry-run')
    ap.add_argument('address', help='hexadecimal function address from config/functions.csv')
    ap.add_argument('--widths', action='store_true', help='also change local types, which can change behavior')
    ap.add_argument('--full', action='store_true', help='build the whole image and update the inventory each time')
    ap.add_argument('--timeout', type=int, default=600, help='seconds for one check (default 600)')
    ap.add_argument('--dry-run', action='store_true', help='print the probes without running them')
    args = ap.parse_args()
    va = int(args.address, 16)
    inventory = read_rows(FUNCTIONS_CSV)
    source = inventory.get(va, {}).get('source')
    if not source:
        raise SystemExit('no source file for that address in config/functions.csv')
    path = os.path.join(ROOT, source)
    relative = os.path.relpath(path, ROOT)
    if probes.dirty(relative):
        raise SystemExit(f'{path} has uncommitted changes: commit or restore it '
                         'before probing, so a hard stop cannot leave a probe behind')
    try:
        original = probes.read_source(path)
    except FileNotFoundError:
        ap.exit(2, f'Cannot find source file "{path}" listed for {va:#x} in config/functions.csv.\n')
    variants = [('baseline', original)] + dead_probes(original, va)
    if args.widths:
        variants += width_probes(original, va)
    print(f'{path}: {len(variants) - 1} probe(s)')
    print(f'  restore with: git checkout -- {relative}')
    print('  dead locals inserted at the top of the body: '
          + ', '.join(decl for _, decl in DEFAULT_DECLS))
    if args.dry_run:
        for label, _ in variants:
            print(f'  {label}')
        return 0
    rows = probe(path, va, variants, args.full, args.timeout)

    def key(row):
        """Put the baseline first (-1) and failures last (one million).
        Rank the rest by score, favoring MATCH on ties."""
        label, result = row
        if label == 'baseline':
            return (-1, 0)
        if isinstance(result, str):
            return (10**6, 0)
        return (result[1], 0 if result[0] == 'MATCH' else 1)
    print('\nprobe' + ' ' * 39 + 'result')
    for label, result in sorted(rows, key=key):
        mark = ' *' if label == 'baseline' else ''
        print(f'{label:44}' + (result if isinstance(result, str) else f'{result[0]} {result[1]}') + mark)
    return 0


if __name__ == '__main__':
    sys.exit(main())
