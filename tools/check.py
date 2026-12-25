"""Builds the project (tools/build.py) and compares every function marked
"// @retail 0x..." against retail. Run python tools/check.py [VA ...].

A full check updates config/functions.csv and build/report.json. A --fast
check writes build/report-fast.json. --scores and --compare-reports work offline.
"""
import argparse
import json
import os
import re
import sys
import time

from capstone import CS_ARCH_X86, CS_MODE_32, Cs

import build
import reduced
from check_reports import compare_reports
from check_targets import (Identity, NEAR, StandinCalls, Targets, dword, awaits_targets, extract,
                           field_starts, find_overload, function_targets, masked_offsets, points_inside,
                           relative_targets, resolve, settle_statuses, straddling_offsets,
                           targets_summary)
from inventory import HAVOK, check_retail, in_scope_owner, read_rows, write_rows
from linkmap import plain_name
from xbe import FUNCTIONS_CSV, ROOT, Xbe, retail_xbe_path


def relative_ok(ours, start, theirs, theirs_va, k):
    """Whether the relative field at offset k agrees with retail. A target
    inside our function must be inside retail's at the same offset; any other
    must leave retail's function."""
    mine = start + k + 4 + dword(ours, k, signed=True)
    target = theirs_va + k + 4 + dword(theirs, k, signed=True)
    if start <= mine < start + len(ours):
        return target - theirs_va == mine - start
    return not theirs_va <= (target & 0xFFFFFFFF) < theirs_va + len(theirs)


def same_callee(ours, start, theirs, theirs_va, k, identity):
    """Whether the relative field at offset k, if it leaves the function, reaches the same function as retail."""
    mine, target = relative_targets(ours, start, theirs, theirs_va, k)
    if identity is None or start <= mine < start + len(ours):
        return True
    return identity.ok(mine, target)


def absolute_ok(ours, start, theirs, theirs_va, k, lo, hi):
    """Whether the absolute field at offset k agrees with retail. When either
    side points inside its own function (a jump table entry) both must point
    at the same offset; otherwise retail's must be an address inside [lo, hi)."""
    mine, value = dword(ours, k), dword(theirs, k)
    if points_inside(ours, start, theirs, theirs_va, k):
        return value - theirs_va == mine - start
    return lo <= value < hi


def compare(ours, theirs, masked):
    for k in range(min(len(ours), len(theirs))):
        if k not in masked and ours[k] != theirs[k]:
            return k
    return None if len(ours) == len(theirs) else min(len(ours), len(theirs))


def _text(ins):
    return f'{ins.mnemonic} {ins.op_str}' if ins else ''


def _decode(md, data, va, k):
    """The instruction at offset k of data, or None past the end or where nothing decodes."""
    return next(md.disasm(data[k:k + 16], va + k, count=1), None)


def differing_instructions(ours, ours_va, theirs, theirs_va, masked, forced=frozenset(), entries=frozenset(), decoded=None):
    """Returns (count, lines, complete). complete is False when the
    disassembly does not cover every byte of both sides. entries: the offsets
    of absolute fields that point inside the function on both sides. No
    instruction starts with its own address field, so where both sides reach
    one of these at the same offset the bytes there are a jump table entry:
    that dword is compared as one line, by the same rule as the instructions,
    and decoding resumes after it. Entries that differ only by layout are
    masked, so they do not count, and the instructions after a table line up
    as they do in the image. decoded: our bytes as the disassembler reads
    them, when they differ from ours (the comparisons always use ours)."""
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    lines, count = [], 0
    oa = ob = 0
    stuck_a = stuck_b = False

    def same_bytes(k, size, y_bytes):
        return all((k + i) not in forced and ((k + i) in masked or ours[k + i] == y_bytes[i]) for i in range(size))

    while True:
        if not (stuck_a or stuck_b) and oa == ob and oa in entries and oa + 4 <= min(len(ours), len(theirs)):
            same = same_bytes(oa, 4, theirs[ob:ob + 4])
            x_text, y_text = f'dd {dword(ours, oa):#x}', f'dd {dword(theirs, ob):#x}'
            oa += 4
            ob += 4
        else:
            x = None if stuck_a else _decode(md, decoded or ours, ours_va, oa)
            y = None if stuck_b else _decode(md, theirs, theirs_va, ob)
            stuck_a, stuck_b = x is None, y is None
            if x is None and y is None:
                break
            same = x is not None and y is not None and x.size == y.size and same_bytes(oa, x.size, y.bytes)
            x_text, y_text = _text(x), _text(y)
            oa += x.size if x else 0
            ob += y.size if y else 0
        count += not same
        lines.append(f'  {"  " if same else "!!"} '
                     f'{x_text:<44} | {y_text}')
    complete = oa == len(ours) and ob == len(theirs)
    return count, lines, complete


def check_function(full, start, theirs, theirs_va, absolute, relative, lo, hi, identity=None):
    """Compares one function. Returns (status, first difference or None,
    disassembly lines, length of our code). identity, if given, also checks
    that each call out of the function reaches the same function as retail."""
    ours = extract(full, theirs)
    # a field counts only when it lies wholly inside both extents
    size = min(len(ours), len(theirs))
    fixups = [*absolute, *relative]
    failed = {k for k in field_starts(start, size, absolute)
              if not absolute_ok(ours, start, theirs, theirs_va, k, lo, hi)}
    failed |= {k for k in field_starts(start, size, relative)
               if not relative_ok(ours, start, theirs, theirs_va, k)
               or not same_callee(ours, start, theirs, theirs_va, k, identity)}
    forced = straddling_offsets(start, size, fixups)
    for k in failed:
        forced.update(range(k, k + 4))
    masked = masked_offsets(start, size, fixups) - forced
    first = compare(ours, theirs, masked)
    offsets = [k for k in forced if k < size]
    if first is not None:
        offsets.append(first)
    if not offsets:
        return 'matched', None, [], len(ours)
    # absolute fields that point inside the function on both sides: jump table entries, and a jmp's table address
    entries = {k for k in field_starts(start, size, absolute) if points_inside(ours, start, theirs, theirs_va, k, True)}
    # decode our side with each field that points inside our function rebased to retail's address, so a
    # jump table that doesn't line up with retail's decodes the same wherever the link places the function
    decoded = bytearray(ours)
    for k in field_starts(start, len(ours), absolute):
        if start <= dword(ours, k) < start + len(ours):
            decoded[k:k + 4] = (dword(ours, k) - start + theirs_va).to_bytes(4, 'little')
    count, lines, complete = differing_instructions(ours, start, theirs, theirs_va, masked, forced, entries,
                                                    bytes(decoded))
    near = complete and len(ours) == len(theirs) and count <= NEAR
    return ('near' if near else 'todo'), min(offsets), lines, len(ours)


def difference_score(status, lines, length, retail_length):
    """How far a function is from retail: its differing instructions (the
    listing's !! lines) plus the difference in length, in bytes. 0 when it
    matches. Only reported; no status depends on it."""
    if status == 'matched':
        return 0
    return sum(1 for line in lines if line.startswith('  !!')) + abs(length - retail_length)


def parse_addresses(texts):
    try:
        return {int(a, 16) for a in texts}
    except ValueError:
        bad = next(a for a in texts if not re.fullmatch(r'(0[xX])?[0-9a-fA-F]+', a))
        raise SystemExit(f'{bad!r} is not a hexadecimal retail address')


def check_unique_markers(marked):
    seen = {}
    for m in marked:
        if m.retail in seen:
            raise SystemExit(f'duplicate @retail {m.retail:#x}: {seen[m.retail].path} {seen[m.retail].name} '
                             f'and {m.path} {m.name}')
        seen[m.retail] = m


def write_report(path, report, merge):
    """Writes the report; a filtered run (merge) updates the entries it checked
    and keeps the rest of an existing report."""
    if merge and os.path.exists(path):
        with open(path, encoding='utf-8') as f:
            report = {**json.load(f), **report}
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(report, f, indent=1, sort_keys=True)


def check_one(m, row, ours, retail, identity, standin_calls, targets):
    """Compares the marked function m (row, its config/functions.csv row) with
    retail in a built image (ours, a reduced.Image), and prints MATCH, DIFF
    with a listing, or MISSING. Returns (its report entry, its symbol in the
    image or None). The entry of a function in the image also lists where its
    address fields lead (function_targets, given targets, a Targets), for
    settle_statuses, which prints MATCH or DIFF instead for a function whose
    status waits for its fields (awaits_targets)."""
    symbol = resolve(ours.linkmap, m, standin_calls)
    if symbol is None:
        print(f'MISSING {m.retail:08x} {m.name}: not in the image '
              '(the linker folded it into an identical function, or nothing references it)')
        return dict(name=m.name, source=m.path, status='todo', size=int(row['size']), ours=0, first_difference=0,
                    score=None), None
    start, end = ours.linkmap.extent(symbol)
    theirs = retail.read(m.retail, int(row['size']))
    window = (start - 3, end)  # every fixup that touches the function
    code = ours.image.read(start, end - start)
    absolute, relative = reduced.fields_within(ours.absolute, *window), reduced.fields_within(ours.relative, *window)
    status, first, lines, length = check_function(
        code, start, theirs, m.retail, absolute, relative,
        retail.base, max(s.va + s.vsize for s in retail.sections), identity)
    score = difference_score(status, lines, length, len(theirs))
    entry = dict(name=m.name, source=m.path, status=status, size=len(theirs), ours=length, first_difference=first,
                 score=score, targets=function_targets(code, start, theirs, m.retail, absolute, relative, targets))
    if first is not None:
        print(f'DIFF   {m.retail:08x} {m.name} at +{first:#x} ({length} bytes, retail {len(theirs)}), score {score}')
        print('\n'.join(lines))
    elif not awaits_targets(entry):
        print(f'MATCH  {m.retail:08x} {m.name}')
    return entry, symbol


FAST_IMAGE = os.path.join('build', 'fast', 'reduced.img')
FAST_PARSED = os.path.join('build', 'fast', 'parsed.pickle')  # build.load_parse_cache
FAST_REPORT = os.path.join('build', 'report-fast.json')
FAST_JOBS = 2  # sources --fast compiles at once
NO_FULL_BUILD = ('no full build (build/halo2.exe and build/halo2.map), so the reduced image leaves out the library '
                 'objects and the address-taking sources one would add; run python tools/check.py once')


def same_code(a, a_symbol, b, b_symbol):
    """Whether two images (reduced.Image) hold the same code for the two
    symbols: the same length and the same bytes, apart from address fields."""
    x, x_masked = a.code(a_symbol)
    y, y_masked = b.code(b_symbol)
    return compare(x, y, x_masked | y_masked) is None


def fast_caveats(ours, symbol, full, identity):
    """What may make a reduced image (ours, a reduced.Image) build the function
    at symbol differently from a full build: calls and references to globals
    that the reduced image leaves out (unresolved: the full build may inline
    such a function, or build differently around such a global), and code that
    differs from the last full build (full, a reduced.FullBuild, or None) for
    the function itself or a function it calls, where their sources and those
    of their own callees went into that build unchanged."""
    direct, calls = ours.callees(symbol)
    unresolved = ours.unresolved_globals(symbol)
    notes = []
    if calls or unresolved:
        what = [f'{n} {kind}{"" if n == 1 else "s"}' for n, kind in ((calls, 'call'), (unresolved, 'global reference'))
                if n]
        notes.append(f'{" and ".join(what)} reach{"es" if calls + unresolved == 1 else ""} what the reduced image '
                     'leaves out (unresolved); the full build may inline such a function, or build differently '
                     'around such a global')
    if full is None:
        return notes
    for s in [symbol, *direct]:
        twin = full.counterpart(s)
        if (twin is None or reduced.library_object(s.object)
                or not all(map(full.unchanged, [s, *(direct if s is symbol else ours.callees(s)[0])]))
                or same_code(ours, s, full, twin)):
            continue
        if s is symbol:
            notes.append('it builds differently here than in the last full build of the same source; '
                         'trust the full check for it')
        else:
            va = identity.address_of.get(s.name)
            name = f'{va:#x}' if va is not None else plain_name(s.name)
            notes.append(f'its callee {name} builds differently here than in the last full build '
                         '(link-time code generation outside the reduced image); trust the full check for it')
    return notes


def missing_markers(wanted, marked):
    unmarked = wanted - {m.retail for m in marked}
    if unmarked:
        print('no @retail marker in src/ for: ' + ', '.join(f'{a:#x}' for a in sorted(unmarked)))
    return unmarked


def inventory_row(marker, rows):
    row = rows.get(marker.retail)
    if row is None:
        raise SystemExit(f'{marker.path}: @retail {marker.retail:#x} is not a function start in config/functions.csv')
    return row


def fast_inputs(root, targets, rows, marked, markers):
    """Include the callees and the sources that pin their calling conventions."""
    units = set().union(*(reduced.reduced_units(m.retail, rows, markers) for m in targets))
    caveats = {m.retail: [] for m in targets}
    full, include = reduced.FullBuild.load(root), ()
    if full is None:
        print(f'CAVEAT {NO_FULL_BUILD}')
    else:
        include = reduced.library_symbols(full.linkmap)
        full_calls = StandinCalls(full.linkmap, full.image, marked)
        found = []
        for m in targets:
            hits = find_overload(full.linkmap, m, full_calls)
            if len(hits) == 1:
                found.append(hits[0])
            else:
                caveats[m.retail].append('not in the last full build, so the sources that take its address '
                                         'there are unknown')
        sources = build.source_objects(root)
        units |= reduced.pinning_units(full.linkmap, full.image, found, sources)
        units |= reduced.named_units(reduced.named_bodies(targets, markers, rows, root), full.linkmap, sources)

    return units, include, full, caveats


def fast_report(ours, retail, rows, marked, markers, targets, full, caveats):
    standin_calls = StandinCalls(ours.linkmap, ours.image, marked)
    identity = Identity(ours.linkmap, rows, markers, standin_calls)
    addresses = Targets(identity, ours.image, retail)
    report = {}
    for m in targets:
        entry, symbol = check_one(m, rows[m.retail], ours, retail, identity, standin_calls, addresses)
        notes = caveats[m.retail] + (fast_caveats(ours, symbol, full, identity) if symbol else [])
        for note in notes:
            print(f'CAVEAT {m.retail:08x} {m.name}: {note}')
        report[f'{m.retail:08x}'] = dict(entry, caveats=([NO_FULL_BUILD] if full is None else []) + notes)
    return report


def fast_check(wanted, retail, jobs, root=ROOT, started=None):
    """--fast: checks the functions marked at the retail addresses in wanted on
    one reduced image, prints the full check's lines
    for each, with CAVEAT lines, and writes build/report-fast.json. Returns the
    exit status: 1 when one differs. started: when the run started
    (time.perf_counter), for the time line."""
    started = time.perf_counter() if started is None else started
    build.load_parse_cache(os.path.join(root, FAST_PARSED))
    rows = read_rows(os.path.join(root, 'config', 'functions.csv'))
    marked, stubs = build.marked_sources(root), build.stub_sources(root)
    markers = marked + stubs
    check_unique_markers(markers)
    if missing_markers(wanted, marked):
        return 1
    targets = [m for m in marked if m.retail in wanted]
    for marker in targets:
        inventory_row(marker, rows)
    units, include, full, caveats = fast_inputs(root, targets, rows, marked, markers)
    timings = {}
    image_path = os.path.join(root, FAST_IMAGE)
    map_path = build.build(root, units=units, image=image_path, include=include, jobs=jobs, reuse=True,
                           timings=timings)
    built = time.perf_counter()
    build.save_parse_cache(os.path.join(root, FAST_PARSED))

    ours = reduced.Image.read(map_path, image_path)
    report = fast_report(ours, retail, rows, marked, markers, targets, full, caveats)
    demoted = settle_statuses(report)
    failed = sum(e['first_difference'] is not None for e in report.values())
    write_report(os.path.join(root, FAST_REPORT), report, merge=False)
    done = time.perf_counter()

    print(f'fast check: {len(targets) - failed} of {len(targets)} match on a reduced image of {len(units)} sources; '
          'only the full check (python tools/check.py) updates config/functions.csv')
    print(targets_summary(report.values(), demoted))
    link, compiled = timings['link'], timings['compiled']
    print(f'time {done - started:.1f}s: prepare {built - started - timings["compile"] - (link or 0):.1f}s, '
          f'compile {compiled} source{"" if compiled == 1 else "s"} {timings["compile"]:.1f}s, '
          f'link {"kept from the last run" if link is None else f"{link:.1f}s"}, compare {done - built:.1f}s')
    return 1 if failed else 0


def print_scores(path):
    """--scores: the unmatched functions of the last full check, as CSV (va,
    score, size, ours, status, source), in address order. A function the
    image lacks (MISSING) has an empty score."""
    if not os.path.exists(path):
        raise SystemExit(f'{path} not found: run the full check (python tools/check.py) first')
    with open(path, encoding='utf-8') as f:
        report = json.load(f)
    print('va,score,size,ours,status,source')
    for va, e in sorted(report.items()):
        if e.get('status') != 'matched':
            score = e.get('score')
            print(f"{va},{'' if score is None else score},{e.get('size')},{e.get('ours')},{e.get('status')},"
                  f"{e.get('source', '')}")
    return 0


def parse_args():
    # `@file` reads arguments one per line, so long address lists stay off the
    # command line (antivirus heuristics flag long runs of hex arguments)
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0], fromfile_prefix_chars='@')
    ap.add_argument('addresses', nargs='*')
    ap.add_argument('--no-build', action='store_true')
    ap.add_argument('--fast', action='store_true',
                    help='check the listed functions on a reduced image; writes only build/report-fast.json')
    ap.add_argument('--jobs', type=int, default=None,
                    help=f'sources compiled at once (default 1, or {FAST_JOBS} with --fast)')
    ap.add_argument('--scores', action='store_true',
                    help='print a CSV of the unmatched functions in build/report.json with their difference scores')
    ap.add_argument('--compare-reports', nargs=2, metavar=('BEFORE', 'AFTER'),
                    help='compare two saved, unfiltered full-check reports by retail address')
    ap.add_argument('--exit-on-loss', action='store_true',
                    help='with --compare-reports, exit 1 if a previously matched address lost its match')
    args = ap.parse_args()
    if args.compare_reports:
        if args.addresses or args.scores or args.fast or args.no_build or args.jobs is not None:
            ap.error('--compare-reports cannot be combined with addresses, --scores, --fast, --no-build or --jobs')
        try:
            lost = compare_reports(*args.compare_reports)
        except ValueError as exc:
            ap.error(str(exc))
        sys.exit(1 if args.exit_on_loss and lost else 0)
    if args.exit_on_loss:
        ap.error('--exit-on-loss requires --compare-reports')
    if args.scores:
        sys.exit(print_scores(os.path.join(ROOT, 'build', 'report.json')))
    return ap, args


def verified_retail_path():
    """Check the configured image before reading any retail bytes."""
    path = retail_xbe_path()
    if not os.path.exists(path):
        raise SystemExit(f'retail XBE not found at {path}: put it at orig/default.xbe or set RETAIL_XBE')
    check_retail(path)
    return path


def main():
    ap, args = parse_args()
    started = time.perf_counter()
    if args.fast and not args.addresses:
        ap.error('--fast checks the functions it is given: list their retail addresses')
    if args.fast and args.no_build:
        ap.error('--fast builds its own reduced image; --no-build is for the full check')
    if args.jobs is not None and args.jobs < 1:
        ap.error('--jobs takes a positive count')
    if args.jobs is not None and args.no_build:
        ap.error('--jobs sets how the build compiles; --no-build does not build')
    retail_path = verified_retail_path()
    wanted = parse_addresses(args.addresses)
    if args.fast:
        sys.exit(fast_check(wanted, Xbe(retail_path), args.jobs or FAST_JOBS, started=started))
    sys.exit(full_check(args, wanted, retail_path))


def full_image(args):
    map_path = os.path.join(ROOT, 'build', build.MAP_NAME)
    exe_path = os.path.join(ROOT, 'build', build.EXE_NAME)
    if args.no_build:
        if os.path.exists(exe_path + '.building'):
            raise SystemExit('full link incomplete; run the checker without --no-build')
        if not os.path.exists(map_path) or not os.path.exists(exe_path):
            raise SystemExit('--no-build needs a previous build (build/halo2.exe and build/halo2.map); run without it first')
    else:
        map_path = build.build(jobs=args.jobs or 1)
    return reduced.Image.read(map_path, exe_path)


def full_check(args, wanted, retail_path):
    ours = full_image(args)
    retail = Xbe(retail_path)
    rows = read_rows(FUNCTIONS_CSV)

    marked = build.marked_sources()
    stubs = build.stub_sources()
    check_unique_markers(marked + stubs)
    standin_calls = StandinCalls(ours.linkmap, ours.image, marked)
    identity = Identity(ours.linkmap, rows, marked + stubs, standin_calls)
    addresses = Targets(identity, ours.image, retail)
    if missing_markers(wanted, marked):
        return 1
    report, claimed = {}, set()
    for m in marked:
        if wanted and m.retail not in wanted:
            continue
        row = inventory_row(m, rows)
        entry, _ = check_one(m, row, ours, retail, identity, standin_calls, addresses)
        claimed.add(m.retail)
        row['source'] = m.path
        report[f'{m.retail:08x}'] = entry
    # fields are settled across the whole run, so only now are the statuses final
    demoted = settle_statuses(report)
    update_inventory(rows, claimed, report, wanted)
    write_report(os.path.join(ROOT, 'build', 'report.json'), report, merge=bool(wanted))
    print_summary(rows, report, demoted)
    return int(any(entry['first_difference'] is not None for entry in report.values()))


def update_inventory(rows, claimed, report, wanted):
    for va in claimed:
        rows[va]['status'] = report[f'{va:08x}']['status']
    if not wanted:
        for va, r in rows.items():
            if r['source'] and va not in claimed:
                r['source'], r['status'] = '', 'todo'
    write_rows(FUNCTIONS_CSV, list(rows.values()))


def print_summary(rows, report, demoted):
    def summary(label, subset):
        done = [r for r in subset if r['status'] == 'matched']
        total, matched = sum(int(r['size']) for r in subset), sum(int(r['size']) for r in done)
        print(f'matched {len(done)} of {len(subset)} {label} '
              f'({matched} of {total} bytes, {100 * matched / max(total, 1):.2f}%)')

    summary('game functions', [r for r in rows.values() if r['owner'] == 'game'])
    summary('Havok functions', [r for r in rows.values() if r['owner'] == HAVOK])
    summary('functions in scope', [r for r in rows.values() if in_scope_owner(r['owner'])])
    print(targets_summary(report.values(), demoted))


if __name__ == '__main__':
    main()
