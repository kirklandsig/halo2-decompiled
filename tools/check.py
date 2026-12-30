"""Build the game and compare functions marked @retail with the Xbox executable.

Start with main() for command dispatch and check_function() for the byte
comparison of one linked function against retail.

Run python tools/check.py [VA ...].
Each VA is a hexadecimal address in the retail executable. Omit the addresses
to check every marker. Supplying addresses limits the comparison to those functions.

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
from check_targets import (Identity, NEAR, StandinCalls, Targets, compare, dword, awaits_targets, extract,
                           field_starts, find_overload, function_targets, leaving_targets, masked_offsets,
                           points_inside, relative_targets, resolve, settle_statuses, straddling_offsets,
                           targets_summary)
from library_code import LibraryCode
from inventory import PHYSLIB, check_retail, in_scope_owner, read_rows, write_rows
from linkmap import plain_name
from source_tree import FUNCTIONS_CSV, ROOT, retail_xbe_path
from xbe import Xbe


def relative_ok(ours, start, theirs, theirs_va, k):
    """Whether the relative field at offset k agrees with retail. A target
    inside our function must be inside retail's at the same offset; any other
    must leave retail's function."""
    mine, target = relative_targets(ours, start, theirs, theirs_va, k)
    if start <= mine < start + len(ours):
        return theirs_va <= target < theirs_va + len(theirs) and target - theirs_va == mine - start
    return not theirs_va <= target < theirs_va + len(theirs)


def same_callee(ours, start, theirs, theirs_va, k, identity):
    """Return True unless identity can prove an external target differs from retail's.

    Internal targets pass, as do cases where identity is missing or inconclusive.
    """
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
        offset = mine - start
        return offset == value - theirs_va and 0 <= offset < min(len(ours), len(theirs))
    return lo <= value < hi


def _text(ins):
    return f'{ins.mnemonic} {ins.op_str}' if ins else ''


def _decode(md, data, va, k):
    """The instruction at offset k of data, or None past the end or where nothing decodes."""
    # A 16-byte window holds even the longest x86 instruction (15 bytes).
    return next(md.disasm(data[k:k + 16], va + k, count=1), None)


def differing_instructions(ours, ours_va, theirs, theirs_va, masked, forced=frozenset(), entries=frozenset(), decoded=None):
    """Return (number of differing lines, side-by-side listing, complete).
    complete means the listing covers every byte of both functions.

    Ignore masked byte offsets. Count forced offsets as differences even
    when the bytes agree. If supplied, decoded replaces ours for disassembly
    only. Byte comparisons always use ours.

    entries gives offsets of absolute fields that point inside both functions.
    If both decoders reach one at the same offset, it starts a jump table
    entry. An instruction's own address field would follow its opcode.
    Compare the four bytes as one line and resume decoding after them."""
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    lines, count = [], 0
    our_offset = retail_offset = 0
    ours_done = retail_done = False

    def same_bytes(k, size, retail_bytes):
        return all((k + i) not in forced
                   and ((k + i) in masked or ours[k + i] == retail_bytes[i])
                   for i in range(size))

    while True:
        if (not (ours_done or retail_done) and our_offset == retail_offset
                and our_offset in entries and our_offset + 4 <= min(len(ours), len(theirs))):
            same = same_bytes(our_offset, 4, theirs[retail_offset:retail_offset + 4])
            our_text = f'dd {dword(ours, our_offset):#x}'
            retail_text = f'dd {dword(theirs, retail_offset):#x}'
            our_offset += 4
            retail_offset += 4
        else:
            our_ins = None if ours_done else _decode(md, decoded or ours, ours_va, our_offset)
            retail_ins = None if retail_done else _decode(md, theirs, theirs_va, retail_offset)
            ours_done, retail_done = our_ins is None, retail_ins is None
            if our_ins is None and retail_ins is None:
                break
            same = (our_ins is not None and retail_ins is not None and our_ins.size == retail_ins.size
                    and same_bytes(our_offset, our_ins.size, retail_ins.bytes))
            our_text, retail_text = _text(our_ins), _text(retail_ins)
            our_offset += our_ins.size if our_ins else 0
            retail_offset += retail_ins.size if retail_ins else 0
        count += not same
        lines.append(f'  {"  " if same else "!!"} '
                     f'{our_text:<44} | {retail_text}')
    complete = our_offset == len(ours) and retail_offset == len(theirs)
    return count, lines, complete


def check_function(full, start, theirs, theirs_va, absolute, relative, lo, hi, identity=None):
    """Compare our linked extent (full, including padding) with retail's bytes.
    absolute and relative give the addresses of fixups in our image. [lo, hi)
    bounds the retail image. identity checks external call and jump targets.

    Return (status, first differing byte offset or None, listing, our code length).
    A match is provisional until settle_statuses checks the remaining targets."""
    ours = extract(full, theirs)
    # Check complete fields by their targets. A field crossing either edge
    # forces a difference wherever it overlaps the common extent.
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


def linked_function(m, row, ours, retail, standin_calls):
    """Return (symbol, start, end, linked bytes, retail's bytes) of marker m, whose inventory row gives the size.
    end is the next symbol's address in the section or the section's end, so the linked bytes can end in fill.
    None if our image lacks it."""
    symbol = resolve(ours.linkmap, m, standin_calls)
    if symbol is None:
        return None
    start, end = ours.linkmap.extent(symbol)
    return symbol, start, end, ours.image.read(start, end - start), retail.read(m.retail, int(row['size']))


def outside_calls(markers, rows, ours, retail, standin_calls):
    """Yield (target in our image, target in retail) for relative calls and jumps that leave our marked functions.
    The displacement must fit entirely within both functions."""
    for m in markers:
        if linked := linked_function(m, rows[m.retail], ours, retail, standin_calls):
            _, start, end, code, theirs = linked
            relative = reduced.fields_within(ours.relative, start, end)
            for _, mine, target in leaving_targets(extract(code, theirs), start, theirs, m.retail, relative):
                yield mine, target


def address_targets(markers, rows, ours, retail, identity, standin_calls):
    """The Targets that checks the address fields of the marked functions. It first compares library
    functions that LibraryCode can identify and that no marker covers, to know where the library variables are."""
    library = LibraryCode(ours, retail, identity)
    library.learn(outside_calls(markers, rows, ours, retail, standin_calls))
    return Targets(identity, ours.image, retail, library=library)


def check_one(m, row, ours, retail, identity, standin_calls, targets):
    """Compare marker m in our built image with the retail bytes sized by
    its inventory row. Return (report entry, linked symbol or None).

    Print MISSING if the symbol is absent, DIFF with a listing if the bytes
    differ, or MATCH if the bytes agree and no target appears to differ.
    Otherwise settle_statuses prints the result after it checks the target
    evidence from the other functions in this run."""
    linked = linked_function(m, row, ours, retail, standin_calls)
    if linked is None:
        print(f'MISSING {m.retail:08x} {m.name}: not in the image '
              '(the linker folded it into an identical function, or nothing references it)')
        return dict(name=m.name, source=m.path, status='todo', size=int(row['size']), ours=0, first_difference=0,
                    score=None), None
    symbol, start, end, code, theirs = linked
    absolute, relative = reduced.overlapping_fields(ours, start, end)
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
    """Return warnings about differences a reduced build may introduce.

    Report unresolved calls and global references in symbol. If a previous
    full build is available, also compare symbol and each direct callee with
    its full-build counterpart. Skip library functions. Only compare a function when its object and
    those of its direct callees are unchanged."""
    direct, unresolved_calls = ours.callees(symbol)
    unresolved_globals = ours.unresolved_globals(symbol)
    notes = []
    if unresolved_calls or unresolved_globals:
        counts = ((unresolved_calls, 'call'), (unresolved_globals, 'global reference'))
        what = [f'{n} {kind}{"" if n == 1 else "s"}' for n, kind in counts if n]
        verb = 'reaches' if unresolved_calls + unresolved_globals == 1 else 'reach'
        notes.append(f'{" and ".join(what)} {verb} what the reduced image '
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
    """Choose inputs for one reduced build of the requested functions (targets).
    marked contains the @retail markers. markers also includes the @stub markers.

    Return (source paths, library symbols to include, last full build or None,
    caveats by retail address). The full build identifies sources that take
    function addresses or define names used by the requested functions."""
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
    """Check the requested markers in the reduced image and attach their
    build caveats. Return the report for settle_statuses to finish."""
    standin_calls = StandinCalls(ours.linkmap, ours.image, marked)
    identity = Identity(ours.linkmap, rows, markers, standin_calls)
    addresses = address_targets(targets, rows, ours, retail, identity, standin_calls)
    report = {}
    for m in targets:
        entry, symbol = check_one(m, rows[m.retail], ours, retail, identity, standin_calls, addresses)
        notes = caveats[m.retail] + (fast_caveats(ours, symbol, full, identity) if symbol else [])
        for note in notes:
            print(f'CAVEAT {m.retail:08x} {m.name}: {note}')
        report[f'{m.retail:08x}'] = dict(entry, caveats=([NO_FULL_BUILD] if full is None else []) + notes)
    return report


def fast_check(wanted, retail, jobs, root=ROOT, started=None):
    """Check all addresses in wanted on one reduced image, compiling up to
    jobs sources at once. Print results and caveats and write build/report-fast.json.
    Return 1 if any address lacks a marker or any function fails to match,
    otherwise 0. started is the perf_counter reading for the start of the run."""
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
    """Print unmatched entries from the saved full-check report as CSV in
    address order. Filtered checks can leave entries from earlier runs in
    this report. A missing function or an unrecorded score leaves score empty."""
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
    """Return the parser and the parsed command-line arguments."""
    # `@file` reads arguments one per line, so long address lists stay off the
    # command line (antivirus heuristics flag long runs of hex arguments)
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0], fromfile_prefix_chars='@')
    ap.add_argument('addresses', nargs='*', help='hexadecimal retail addresses (default: all marked functions)')
    ap.add_argument('--no-build', action='store_true', help='reuse the last full build')
    ap.add_argument('--fast', action='store_true',
                    help='check the listed functions on a reduced image; save results only in build/report-fast.json')
    ap.add_argument('--jobs', type=int, default=None,
                    help=f'sources compiled at once (default 1, or {FAST_JOBS} with --fast)')
    ap.add_argument('--scores', action='store_true',
                    help='print a CSV of the unmatched functions in build/report.json with their difference scores')
    ap.add_argument('--compare-reports', nargs=2, metavar=('BEFORE', 'AFTER'),
                    help='compare two saved, unfiltered full-check reports by retail address')
    ap.add_argument('--exit-on-loss', action='store_true',
                    help='with --compare-reports, exit 1 if a previously matched address lost its match')
    return ap, ap.parse_args()


def verified_retail_path():
    """Return the configured XBE path after verifying the file's SHA-256 digest."""
    path = retail_xbe_path()
    if not os.path.exists(path):
        raise SystemExit(f'retail XBE not found at {path}: put it at orig/default.xbe or set RETAIL_XBE')
    check_retail(path)
    return path


def main():
    ap, args = parse_args()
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
    """Check the full image and update the inventory and report. An empty
    wanted selects every @retail marker. Return 1 if there are no markers,
    a requested marker is missing or a checked function fails to match."""
    ours = full_image(args)
    retail = Xbe(retail_path)
    rows = read_rows(FUNCTIONS_CSV)

    marked = build.marked_sources()
    stubs = build.stub_sources()
    check_unique_markers(marked + stubs)
    standin_calls = StandinCalls(ours.linkmap, ours.image, marked)
    identity = Identity(ours.linkmap, rows, marked + stubs, standin_calls)
    if missing_markers(wanted, marked):
        return 1
    selected = [m for m in marked if not wanted or m.retail in wanted]
    if not selected:
        print('no @retail markers in src/. The inventory and report are unchanged.')
        return 1
    for m in selected:
        inventory_row(m, rows)
    addresses = address_targets(selected, rows, ours, retail, identity, standin_calls)
    report, claimed = {}, set()
    for m in selected:
        row = rows[m.retail]
        entry, _ = check_one(m, row, ours, retail, identity, standin_calls, addresses)
        claimed.add(m.retail)
        row['source'] = m.path
        report[f'{m.retail:08x}'] = entry
    # A verified offset into a global in one function can establish that
    # a smaller offset in another function also lies inside that global.
    demoted = settle_statuses(report)
    update_inventory(rows, claimed, report, wanted)
    write_report(os.path.join(ROOT, 'build', 'report.json'), report, merge=bool(wanted))
    print_summary(rows, report, demoted)
    return int(any(entry['first_difference'] is not None for entry in report.values()))


def update_inventory(rows, claimed, report, wanted):
    """Save final statuses for the addresses checked. On an unfiltered run,
    also clear the source and reset the status of rows whose markers disappeared."""
    for va in claimed:
        rows[va]['status'] = report[f'{va:08x}']['status']
    if not wanted:
        for va, r in rows.items():
            if r['source'] and va not in claimed:
                r['source'], r['status'] = '', 'todo'
    write_rows(FUNCTIONS_CSV, list(rows.values()))


def print_summary(rows, report, demoted):
    """Print match totals for the full inventory and target totals for this run only."""
    def summary(label, subset):
        done = [r for r in subset if r['status'] == 'matched']
        total, matched = sum(int(r['size']) for r in subset), sum(int(r['size']) for r in done)
        print(f'matched {len(done)} of {len(subset)} {label} '
              f'({matched} of {total} bytes, {100 * matched / max(total, 1):.2f}%)')

    summary('game functions', [r for r in rows.values() if r['owner'] == 'game'])
    summary('physics library functions', [r for r in rows.values() if r['owner'] == PHYSLIB])
    summary('functions in scope', [r for r in rows.values() if in_scope_owner(r['owner'])])
    print(targets_summary(report.values(), demoted))


if __name__ == '__main__':
    main()
