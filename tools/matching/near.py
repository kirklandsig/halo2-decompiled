"""Summarizes functions whose status is near in config/functions.csv.

Run python tools/matching/near.py [--list] to print totals by source file
and optionally each function. No build or retail image is needed.
"""
import argparse
import sys
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory import read_rows
from xbe import FUNCTIONS_CSV


def near_rows(rows):
    """Near-status rows, smallest first."""
    found = [r for r in rows.values() if r.get('status') == 'near']
    return sorted(found, key=lambda r: (int(r['size']), r['va']))


def near_by_source(rows):
    """Return near rows and a list of (source file, byte count, rows) groups.

    Sort by decreasing byte count, breaking ties by file name. Put an
    unnamed file ('') last among ties. Each group keeps the near
    rows' smallest-first order."""
    found = near_rows(rows)
    groups = {}
    for r in found:
        groups.setdefault((r.get('source') or '').replace('\\', '/'), []).append(r)
    ordered = [(source, sum(int(r['size']) for r in group), group)
               for source, group in groups.items()]
    ordered.sort(key=lambda g: (-g[1], g[0] == '', g[0]))
    return found, ordered


def _plural(count, word):
    return f'{count} {word}' + ('' if count == 1 else 's')


def format_report(found, groups, list_functions=False):
    """The text tools/matching/near.py prints. Ends with a newline."""
    nbytes = sum(int(r['size']) for r in found)
    lines = [f'near {_plural(len(found), "function")}, {nbytes} bytes, {_plural(len(groups), "source file")}']
    for source, size, group in groups:
        lines.append(f'{source or "-"} ({_plural(len(group), "function")}, {size} bytes)')
        if list_functions:
            lines += [f'  {r["va"]} {r["size"]}' for r in group]
    return '\n'.join(lines) + '\n'


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--list', action='store_true', help='print each near function under its source file')
    ap.add_argument('--csv', default=FUNCTIONS_CSV, help='functions csv (default: config/functions.csv)')
    args = ap.parse_args(argv)
    rows = read_rows(args.csv)
    if not rows:
        print(f'no rows in {args.csv}', file=sys.stderr)
        return 1
    sys.stdout.write(format_report(*near_by_source(rows), list_functions=args.list))
    return 0


if __name__ == '__main__':
    sys.exit(main())
