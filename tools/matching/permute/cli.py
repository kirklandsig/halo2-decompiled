"""Try different ways to write a marked function to match the retail bytes.

Run python tools/matching/permute.py VA with optional search limits. Prints
the best diff. Only --write and --write-only-match can update the source.
"""
import argparse
import difflib
import functools
import os
import sys

import build
import check
from inventory import read_rows
from xbe import FUNCTIONS_CSV, ROOT

from .batch import BATCH_AUDIT, DEFAULT_CHECK_BATCH, check_mutations
from .scoring import DEFAULT_TRIES, WORST
from .search import run, run_fast


def unmatched_callees(va):
    """Return the addresses of decompiled functions called by va that still lack a retail match.

    Read calls and match status from config/functions.csv. Consider only
    functions marked @retail in the source, excluding stubs, unmarked
    library code and calls to va itself. Once va matches, its recursive
    calls already match too.

    With link-time code generation (LTCG), the compiler chooses argument
    registers based on the callee's code. An unmatched callee may read
    different registers. Even a caller whose bytes match retail can then
    pass two arguments in the wrong order.
    """
    rows = read_rows(FUNCTIONS_CSV)
    decompiled = {m.retail for m in build.marked_sources(ROOT)}
    calls = [int(c, 16) for c in rows.get(va, {}).get('calls', '').split()]
    return [c for c in calls if c != va and c in decompiled and rows.get(c, {}).get('status') != 'matched']


def parser():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0],
                                 epilog='A match scores zero. Count one point per flagged line, then add one per '
                                        'four whole bytes of length difference. A difference with no flagged line '
                                        'costs just one point.')
    ap.add_argument('address', help='retail address of a function marked // @retail in src/')
    ap.add_argument('--tries', type=int, default=None,
                    help=f'default {DEFAULT_TRIES}; with --fast and --time-limit, as many as the time allows')
    ap.add_argument('--seed', type=int, default=0)
    ap.add_argument('--time-limit', type=float, default=None, help='seconds')
    writes = ap.add_mutually_exclusive_group()
    writes.add_argument('--write', action='store_true', help='write a strictly better variant back to the source file')
    writes.add_argument('--write-only-match', action='store_true',
                        help='write the variant back only when its full-build score improves to zero and '
                             'config/functions.csv lists every other decompiled function it calls as matched. '
                             'The score skips the separate address-target check')
    ap.add_argument('--fast', action='store_true',
                    help='score on a reduced image; a full build confirms each improvement')
    ap.add_argument('--jobs', type=int, default=1, help='with --fast: scorers working in parallel')
    ap.add_argument('--depth', type=int, default=None,
                    help='with --fast: follow callees only this many levels (default: all)')
    ap.add_argument('--context', action='append', default=[], metavar='VA',
                    help='with --fast: another function whose units the reduced image also builds (repeatable)')
    ap.add_argument('--allow-mismatch', action='store_true',
                    help='with --fast: search even when the reduced image scores the original differently, '
                         'confirming each improvement with a full build')
    ap.add_argument('--anneal', action='store_true',
                    help='with --fast: simulated annealing with restarts, and the typed mutations too')
    ap.add_argument('--batch', type=int, default=None, metavar='K',
                    help='with --fast, build up to K variants together as renamed copies and reuse scores for '
                         'repeated code except during audits. Score variants individually when no key is available. '
                         'With --check-mutations, compile up to K variants at a time')
    ap.add_argument('--check-mutations', action='store_true',
                    help='compile a few single-mutation variants of the function for every mutation, in batches, '
                         'and print how many of each do not compile (no search)')
    ap.add_argument('--audit', type=float, default=BATCH_AUDIT, metavar='SHARE',
                    help=f'with --batch: the share of repeats scored anyway (default {BATCH_AUDIT})')
    return ap


def parse_args():
    ap = parser()
    args = ap.parse_args()
    if args.jobs < 1 or (args.jobs > 1 and not args.fast):
        ap.error('--jobs takes a positive count, and needs --fast')
    if args.depth is not None and (args.depth < 0 or not args.fast):
        ap.error('--depth takes a count of levels, and needs --fast')
    if args.anneal and not args.fast:
        ap.error('--anneal needs --fast')
    if args.context and not args.fast:
        ap.error('--context needs --fast')
    if args.allow_mismatch and not args.fast:
        ap.error('--allow-mismatch needs --fast')
    if args.batch is not None and (args.batch < 1 or not (args.fast or args.check_mutations)):
        ap.error('--batch needs a positive count of variants and either --fast or --check-mutations')
    if not 0 <= args.audit <= 1:
        ap.error('--audit takes a share from 0 to 1')
    return args


def print_mutations(results):
    """Print check_mutations results by decreasing failure count, then by name.
    Each example pairs the first compiler error with up to four changed lines from the variant's diff."""
    for name, (made, failed, example) in sorted(results.items(), key=lambda r: (-r[1][1], r[0])):
        print(f'{name:28} {made:3} variants, {failed:3} do not compile'
              + (f': {example[0]}' if example else ''))
        for line in (example[1] if example else []):
            print(f'{"":32}{line}')


def print_result(args, result):
    """Summarize the search. With --fast, fast_best is the reduced-image
    score of the variant that scored best in the full build."""
    rate = result.tries / result.seconds if result.seconds else 0
    if args.fast:
        print(f'{result.tries} tries in {result.seconds:.1f}s ({rate:.2f} tries/s); reduced image: best '
              f'{result.fast_best} (baseline {result.fast_baseline}); full image: best {result.best} '
              f'(baseline {result.baseline}), {result.confirmations} confirming builds'
              + (' MATCH' if result.best == 0 else ''))
        if result.sieve is not None:
            s = result.sieve
            print(f'batch sieve: {s.batches} batches in {s.seconds:.1f}s; {s.new} variants with new code scored, '
                  f'{s.repeats} repeats given their code\'s score, {s.failed} copies did not compile, {s.unkeyed} '
                  f'unkeyed; {s.audits} repeats audited, {s.hidden} hidden changes')
        if args.anneal:
            scores = ', '.join(f'{"failed" if score == WORST else score}: {count}'
                               for score, count in sorted((result.scores or {}).items()))
            print(f'annealing: ended by {result.end}; {result.uphill} worse variants taken, {result.restarts} restarts; '
                  f'variants by reduced-image score: {scores}')
    else:
        print(f'{result.tries} tries in {result.seconds:.1f}s ({rate:.2f} tries/s); '
              f'best score {result.best} (baseline {result.baseline})' + (' MATCH' if result.best == 0 else ''))


def write_improvement(va, args, result):
    """Print the diff for a strict improvement in the full build, even with --fast.
    --write saves any such improvement. --write-only-match also requires a
    score of zero and no unmatched decompiled callees."""
    if result.best < result.baseline:
        diff = ''.join(difflib.unified_diff(result.original.splitlines(True), result.text.splitlines(True),
                                            'a/src', 'b/src'))
        print(diff)
        pending = unmatched_callees(va) if args.write_only_match and result.best == 0 else []
        if args.write or (args.write_only_match and result.best == 0 and not pending):
            marked = next(m for m in build.marked_sources() if m.retail == va)
            with open(os.path.join(ROOT, marked.path), 'w', encoding='utf-8', newline='') as f:
                f.write(result.text)
            print(f'wrote {marked.path}')
        elif pending:
            print('not written: it calls ' + ', '.join(f'{c:#x}' for c in pending) + ', which do not match retail '
                  'yet, so the match may pass them arguments in registers their retail code does not read; '
                  'check it by hand')
        elif args.write_only_match:
            print('not written: --write-only-match writes only a variant that matches retail')


def main():
    args = parse_args()
    va = check.parse_addresses([args.address]).pop()
    context = tuple(check.parse_addresses(args.context))
    if args.check_mutations:
        results = check_mutations(va, seed=args.seed, k=args.batch or DEFAULT_CHECK_BATCH)
        print_mutations(results)
        sys.exit(0)
    # Make progress visible during the search even when stdout goes to a file.
    log = functools.partial(print, flush=True)
    if args.fast:
        result = run_fast(va, args.tries, args.seed, args.time_limit, jobs=args.jobs, depth=args.depth,
                          anneal=args.anneal, context=context, allow_mismatch=args.allow_mismatch, log=log,
                          batch=args.batch, audit=args.audit)
    else:
        result = run(va, DEFAULT_TRIES if args.tries is None else args.tries, args.seed, args.time_limit, log=log)
    print_result(args, result)
    write_improvement(va, args, result)
    sys.exit(0)
