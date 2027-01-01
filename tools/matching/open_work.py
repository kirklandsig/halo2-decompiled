"""Lists work a contributor can claim, from a saved copy of issue #9.

Run python tools/matching/open_work.py --claims FILE [N] to print source
files and ready functions outside personal claims. FILE is the Markdown
of issue #9's Active claims table. N limits each list separately (default 15).
Disabled drafts are omitted. Maintainer lanes remain open.
"""
import argparse
import collections
import sys
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory import read_rows
from matching.drafts import disabled_addresses
from matching.ready import claim_rows, covers, merge_spans, read_claims_file, ready, without_claims
from xbe import FUNCTIONS_CSV

MAX_CLAIM_SPAN = 0x2000
REPO_CLAIMS = 'https://github.com/kirklandsig/halo2-decompiled/issues/9'


def person_claims(text, warn=None):
    """Merged spans of the rows a person holds ("@user"), not a maintainer lane."""
    return merge_spans([s for who, spans in claim_rows(text, warn)
                        if who.startswith('@') and 'maintainer' not in who.lower()
                        for s in spans])


def open_files(rows, claimed, disabled=()):
    """[(file, vas, unmatched bytes, counts)] for source files with unmatched
    game functions and none in a person's claim, fewest unmatched bytes first.
    Addresses in disabled have a draft already, so they are left out."""
    by_file = collections.defaultdict(list)
    for va, r in rows.items():
        src = r.get('source') or ''
        if va in disabled:
            continue
        if r['owner'] == 'game' and src.startswith('src/') and not src.startswith('src/stubs/'):
            by_file[src].append(va)
    out = []
    for src, vas in by_file.items():
        if any(covers(claimed, va) for va in vas):
            continue
        counts = collections.Counter(rows[va]['status'] for va in vas)
        left = sum(int(rows[va]['size']) for va in vas if rows[va]['status'] != 'matched')
        if left:
            out.append((src, sorted(vas), left, counts))
    return sorted(out, key=lambda f: (f[2], f[0]))


def claim_text(rows, entry):
    """Format an open_files entry for a draft pull request.

    Claim the range from the first to the last function start if they
    are at most MAX_CLAIM_SPAN bytes apart. Otherwise list unmatched starts only."""
    src, vas = entry[0], entry[1]
    if vas[-1] - vas[0] <= MAX_CLAIM_SPAN:
        return f'Retail range claimed: `0x{vas[0]:x}`-`0x{vas[-1]:x}` ({src})'
    unmatched = [va for va in vas if rows[va]['status'] != 'matched']
    return 'Retail range claimed: ' + ', '.join(f'`0x{va:x}`' for va in unmatched) + f' (the unmatched functions of {src})'


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('count', nargs='?', type=int, default=15)
    ap.add_argument('--claims', metavar='FILE', required=True,
                    help='saved copy of issue #9 (its Active claims table)')
    args = ap.parse_args()
    text = read_claims_file(args.claims)
    if not claim_rows(text):
        ap.error('no claims table found (expected a saved copy of issue #9)')
    claimed = person_claims(text, warn=lambda msg: print(f'warning: {msg}', file=sys.stderr))
    rows = read_rows(FUNCTIONS_CSV)
    disabled = disabled_addresses()
    hidden = sum(1 for va in disabled if rows.get(va) and rows[va]['status'] != 'matched')
    if hidden:
        print(f'{hidden} disabled drafts are not offered (see tools/matching/drafts.py)', file=sys.stderr)

    files = open_files(rows, claimed, disabled)
    print(f'Open source files: {len(files)} with unmatched functions outside every person\'s claim.')
    print('Fewest unmatched bytes first. near = differs by at most two instructions.\n')
    print(f'{"file":38} {"retail range":24} {"funcs":>5} {"match":>5} {"near":>4} {"todo":>4} {"bytes left":>10}')
    for src, vas, left, c in files[:args.count]:
        span = f'0x{vas[0]:x}-0x{vas[-1]:x}'
        print(f'{src:38} {span:24} {len(vas):5} {c["matched"]:5} {c["near"]:4} {c["todo"]:4} {left:10}')
    if files:
        print('\nTo claim the first, open a draft pull request whose description says:\n  ' + claim_text(rows, files[0]))

    fresh = without_claims(ready(rows, disabled=disabled), claimed)
    print(f'\nNot decompiled yet, callees done or in the same recursive group: {len(fresh)} functions outside every person\'s claim.')
    print(f'Smallest first: va, size, calls. Claim one, or a range of up to {MAX_CLAIM_SPAN:#x} bytes around it.')
    for r in fresh[:args.count]:
        print(f'  {r["va"]} {r["size"]:>5}  {r["calls"] or "-"}')
    print(f'\nCheck the open pull requests too, and record your claim on {REPO_CLAIMS}.')


if __name__ == '__main__':
    main()
