"""Sweeps a source file's "// @flags" variants and reports each target's score.

Run python tools/matching/flag_sweep.py VA [VA ...] [--full] [--dry-run].
Give hexadecimal retail addresses from one clean source file. The sweep
runs check.py on a reduced image by default. With --full, each check also
updates the inventory. The sweep restores only the source file, and a
hard kill can prevent that.
"""
import argparse
import os
import re
import sys
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from build import FLAGS_LINES
from inventory import read_rows
from matching import probes
from xbe import FUNCTIONS_CSV, ROOT

FLAGS_LINE = re.compile(r'^(?P<pre>\s*//\s*@flags\s+)(?P<flags>.*?)(?P<post>\s*)$')
# flag axis: (name, the tokens it owns, the spellings to try)
AXES = (
    ('optimization', re.compile(r'^/O[012dx]$'), ('/Od', '/O1', '/O2', '/Ox')),
    ('favor', re.compile(r'^/O[st]$'), ('/Os', '/Ot')),
    ('inlining', re.compile(r'^/Ob[012]$'), ('/Ob0', '/Ob1', '/Ob2')),
    ('frame pointer', re.compile(r'^/Oy-?$'), ('/Oy', '/Oy-')),
    ('intrinsics', re.compile(r'^/Oi-?$'), ('/Oi', '/Oi-')),
    ('exceptions', re.compile(r'^/GX-?$|^/EH\w*$'), ('/GX', '/GX-')),
    ('SSE', re.compile(r'^/arch:SSE2?$'), ('/arch:SSE', '/arch:SSE2')),
    # /Gr is what the build adds; /Gd and /Gz are the alternatives worth trying
    ('convention', re.compile(r'^/G[rdsz]$'), ('/Gd', '/Gz')),
)

# Try /Ob1 with both size and speed optimisation. variants() discards
# any flag set already tried on a single axis.
COMBINATIONS = (
    ('/O1', '/Ob1'),
    ('/O2', '/Ob1'),
    ('/Ob0',),
    ('/Ob1',),
    ('/Oy',),
    ('/GX-',),
)


def parse_flags(text):
    """Return the first @flags tokens within FLAGS_LINES, or [].
    This reads only the source. The build also has a files.json fallback."""
    for line in text.splitlines()[:FLAGS_LINES]:
        m = FLAGS_LINE.match(line)
        if m:
            return m.group('flags').split()
    return []


def with_flags(text, flags):
    """text with its first "// @flags ..." line within FLAGS_LINES set to flags.
    Insert the line at the top if that search finds none."""
    lines = text.splitlines(keepends=True)
    for i, line in enumerate(lines[:FLAGS_LINES]):
        body = line.rstrip('\r\n')
        ending = line[len(body):]
        m = FLAGS_LINE.match(body)
        if m:
            lines[i] = m.group('pre') + ' '.join(flags) + (m.group('post') or '') + ending
            return ''.join(lines)
    return '// @flags ' + ' '.join(flags) + '\n' + text


def _with(flags, token):
    """flags with token in place of its axis's token, or appended."""
    axis = next((pattern for name, pattern, options in AXES if token in options), None)
    out = list(flags)
    if axis is not None:
        for i, t in enumerate(out):
            if axis.match(t):
                out[i] = token
                return tuple(out)
    if token not in out:
        out.append(token)
    return tuple(out)


def variants(flags):
    """The current flags, one-axis alternatives, and the combinations, deduped
    and with the baseline first."""
    base = tuple(flags)
    out = [base]
    seen = {base}
    for name, pattern, options in AXES:
        for token in options:
            v = _with(base, token)
            if v != base and v not in seen:
                out.append(v)
                seen.add(v)
    for combination in COMBINATIONS:
        v = base
        for token in combination:
            v = _with(v, token)
        if v != base and v not in seen:
            out.append(v)
            seen.add(v)
    return out


def results(output):
    """Keep the last result for each address."""
    return dict(probes.result_lines(output))


def sweep(path, targets, flag_sets, full, timeout, dry, stream=sys.stdout):
    """Run check.py for each flag set and restore path when the sweep ends.

    Return (flags, results) pairs. Results map each target address to
    (status, score), or are a failure message if any target lacks a result.
    A dry run lists the flag sets on stream and returns an empty list."""
    original = probes.read_source(path)
    rows = []
    with probes.restore_source(path, original):
        for flags in flag_sets:
            label = ' '.join(flags)
            if dry:
                stream.write('would run: ' + label + '\n')
                continue
            probes.write_source(path, with_flags(original, flags))
            output = probes.run_check(targets, full, timeout)
            found = results(output or '')
            if output is None or any(va not in found for va in targets):
                message = probes.failure(output, 120)
                rows.append((flags, message))
            else:
                rows.append((flags, found))
                message = '  '.join(f'{va:08x} {found[va][0]} {found[va][1]}' for va in targets)
            probes.progress(stream, label, message)
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('addresses', nargs='+', help='retail addresses, all in one source file')
    ap.add_argument('--full', action='store_true', help='build the whole image for each variant (slow)')
    ap.add_argument('--timeout', type=int, default=600, help='seconds for one check (default 600)')
    ap.add_argument('--dry-run', action='store_true', help='print the flag sets without running them')
    args = ap.parse_args()
    wanted = [int(a, 16) for a in args.addresses]
    inventory = read_rows(FUNCTIONS_CSV)
    paths = {inventory[va].get('source') for va in wanted if va in inventory}
    if len(paths) != 1 or None in paths:
        raise SystemExit('the addresses must all be in one source file recorded in config/functions.csv')
    path = os.path.join(ROOT, paths.pop())
    if probes.dirty(os.path.relpath(path, ROOT)):
        raise SystemExit(f'{path} has uncommitted changes: commit or restore it '
                         'before a sweep, so a hard stop cannot leave variant flags behind')
    current = parse_flags(probes.read_source(path))
    print(f'{path}: current flags {" ".join(current) or "(default)"}')
    print(f'  restore with: git checkout -- {os.path.relpath(path, ROOT)}')
    flag_sets = variants(current)
    print(f'{len(flag_sets)} flag set(s)')
    rows = sweep(path, wanted, flag_sets, args.full, args.timeout, args.dry_run)
    if args.dry_run:
        return 0
    baseline = tuple(current)

    def key(row):
        """Rank by the worst target score, favouring the baseline on ties.
        Failures get a score of one million to put them last."""
        flags, found = row
        if isinstance(found, str):
            return (10**6, 0)
        return (max(score for status, score in found.values()), 0 if flags == baseline else 1)
    print('\nflags' + ' ' * 39 + 'result')
    for flags, found in sorted(rows, key=key):
        mark = ' *' if flags == baseline else ''
        if isinstance(found, str):
            print(f'{" ".join(flags):44}{found}')
        else:
            print(f'{" ".join(flags):44}' + '  '.join(
                f'{va:08x} {status} {score}' for va, (status, score) in found.items()) + mark)
    return 0


if __name__ == '__main__':
    sys.exit(main())
