"""List unwritten functions ready to decompile, smallest first.

Run python tools/matching/ready.py [N] [--claims FILE] [--owner third:physics_library].
Print addresses, sizes, names and calls for up to N functions (default 20).
Skip disabled drafts and, with --claims, addresses in the Active claims table.

Start with ready() for the work queue and main() for the command line.
components() groups mutually recursive functions. To read the Active claims
table from issue #9, start with claim_rows() for individual claims or
parse_claims() for merged ranges. open_work.py uses claim_rows() to select
personal claims and without_claims() to filter the queue.
"""
import argparse
import bisect
import codecs
import re
import sys
from pathlib import Path

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from inventory import read_rows
from matching.drafts import disabled_addresses
from xbe import FUNCTIONS_CSV

DESCRIPTION = """List unwritten functions ready to decompile, smallest first.
Functions that call each other can be unfinished together. Outside that group,
each known callee with the same owner must match retail or have source.
Unknown addresses and calls to other owners' functions do not block the group."""

_RANGE = re.compile(r'`(0x[0-9a-fA-F]+)`\s*[–—-]\s*`(0x[0-9a-fA-F]+)`')
_SPAN_RANGE = re.compile(r'`(0x[0-9a-fA-F]+)\s*[–—-]\s*(0x[0-9a-fA-F]+)`')  # `0xa–0xb`
_ADDR = re.compile(r'`(0x[0-9a-fA-F]+)`')
_CODE = re.compile(r'`([^`]*)`')
_HEADING = re.compile(r'^ {0,3}(#{1,6})(?:\s|$)')
_EXCEPT = re.compile(r'\(([^)]*\bexcept\b[^)]*)\)', re.IGNORECASE)


def components(graph):
    """Return sets of mutually reachable nodes in the caller-to-callees graph.
    Ignore edges to nodes outside the graph.

    In Tarjan's algorithm, work holds the unfinished depth-first searches.
    stack holds visited nodes that have yet to join a component. index gives
    discovery order and low tracks the earliest reachable discovery index
    through the search subtree and an edge back to the stack."""
    index, low, on_stack, stack, out = {}, {}, set(), [], []
    for root in graph:
        if root in index:
            continue
        work = [(root, iter(graph.get(root, ())))]
        index[root] = low[root] = len(index)
        stack.append(root)
        on_stack.add(root)
        while work:
            node, edges = work[-1]
            for nxt in edges:
                if nxt not in graph:
                    continue
                if nxt not in index:
                    index[nxt] = low[nxt] = len(index)
                    stack.append(nxt)
                    on_stack.add(nxt)
                    work.append((nxt, iter(graph.get(nxt, ()))))
                    break
                if nxt in on_stack:
                    low[node] = min(low[node], index[nxt])
            else:
                work.pop()
                if work:
                    low[work[-1][0]] = min(low[work[-1][0]], low[node])
                # A component root closes the group from the top of the stack through node.
                if low[node] == index[node]:
                    group = set()
                    while True:
                        n = stack.pop()
                        on_stack.discard(n)
                        group.add(n)
                        if n == node:
                            break
                    out.append(group)
    return out


def _span_list(text, warn=None):
    """Inclusive spans from `0xa`–`0xb`, `0xa–0xb` and lone `0xa` code spans.

    If supplied, warn receives a diagnostic for each unrecognized code span
    containing 0x."""
    spans = []
    rest = text
    for pattern in (_RANGE, _SPAN_RANGE):
        for m in pattern.finditer(rest):
            a, b = int(m.group(1), 16), int(m.group(2), 16)
            if a > b:
                a, b = b, a
            spans.append((a, b))
        rest = pattern.sub(' ', rest)
    for m in _ADDR.finditer(rest):
        v = int(m.group(1), 16)
        spans.append((v, v))
    if warn:
        for m in _CODE.finditer(_ADDR.sub(' ', rest)):
            if '0x' in m.group(1).lower():
                warn(f'not read as an address or range: `{m.group(1)}`')
    return spans


def merge_spans(spans):
    """Return sorted inclusive ranges, merging overlaps and adjacent ranges.
    Discard ranges whose start exceeds their end."""
    spans = sorted(s for s in spans if s[0] <= s[1])
    out = []
    for a, b in spans:
        if out and a <= out[-1][1] + 1:
            out[-1] = (out[-1][0], max(out[-1][1], b))
        else:
            out.append((a, b))
    return out


def _subtract(claimed, holes):
    """Return the pieces of the claimed ranges left after removing each inclusive hole."""
    parts = list(claimed)
    for hlo, hhi in holes:
        nxt = []
        for a, b in parts:
            if hhi < a or hlo > b:
                nxt.append((a, b))
                continue
            if a < hlo:
                nxt.append((a, hlo - 1))
            if b > hhi:
                nxt.append((hhi + 1, b))
        parts = nxt
    return parts


def _active_section(lines):
    """Return the lines after the last heading containing 'Active claims'.
    Taking the last match skips a saved issue title above the actual section.
    Keep subheadings and stop at the next heading of equal or higher rank.

    Without a matching heading, start at the beginning and stop at the
    first heading after a table row."""
    start, level, found = 0, 6, False
    for i, line in enumerate(lines):
        m = _HEADING.match(line)
        if m and 'active claims' in line.lower():
            start, level, found = i + 1, len(m.group(1)), True
    seen_row = False
    for i in range(start, len(lines)):
        m = _HEADING.match(lines[i])
        if m and len(m.group(1)) <= level and (found or seen_row):
            return lines[start:i]
        if lines[i].lstrip().startswith('|'):
            seen_row = True
    return lines[start:]


def read_claims_file(path):
    """Read the saved Markdown as UTF-8 or, with a UTF-16 byte order mark, UTF-16."""
    with open(path, 'rb') as fh:
        data = fh.read()
    # Windows PowerShell 5 redirects gh output as UTF-16 with a BOM.
    encoding = 'utf-16' if data.startswith((codecs.BOM_UTF16_LE, codecs.BOM_UTF16_BE)) else 'utf-8-sig'
    return data.decode(encoding)


def claim_rows(text, warn=None):
    """Return (who, spans) pairs from the Active claims table in issue #9.
    Read the claimant from the first cell and inclusive address ranges from
    the second. Remove parenthesized 'except' ranges from their own row.

    Pass warn to _span_list to report unrecognized address formats."""
    text = text.replace('\r\n', '\n').replace('\r', '\n')
    rows = []
    for line in _active_section(text.split('\n')):
        raw = line.strip()
        if not raw.startswith('|'):
            continue
        cells = [c.strip() for c in raw.strip('|').split('|')]
        if len(cells) < 2:
            continue
        head = cells[1].lower().replace(' ', '')
        if head in ('retailrange', '---') or set(head) <= set('-:'):
            continue
        cell = cells[1]
        holes = []
        for m in _EXCEPT.finditer(cell):
            holes += _span_list(m.group(1), warn)
        # A hole applies only to this row. Another row may claim the same
        # addresses (lane I's "except the UI screens", which the UI lane lists).
        rows.append((cells[0], _subtract(_span_list(_EXCEPT.sub(' ', cell), warn), holes)))
    return rows


def parse_claims(text, warn=None):
    """Merged inclusive ranges from an issue #9 Active claims table (every
    row; see claim_rows). Returns [] when the table has no addresses."""
    return merge_spans([s for _, spans in claim_rows(text, warn) for s in spans])


def covers(claims, va):
    """True when va lies in one of the merged inclusive ranges."""
    # The second key exceeds every retail address, so a range starting at va is included.
    i = bisect.bisect_right(claims, (va, 1 << 64)) - 1
    return i >= 0 and claims[i][0] <= va <= claims[i][1]


def without_claims(rows, claims):
    """Keep rows whose starting addresses fall outside the merged claims, in input order."""
    return [r for r in rows if not covers(claims, int(r['va'], 16))]


def _by_size(r):
    return int(r['size']), r['va']


def ready(rows, owner='game', disabled=()):
    """Return unwritten rows for owner, sorted by size and then address.
    rows maps integer retail addresses to inventory rows.

    Treat mutually recursive functions as one group. Every known callee
    outside the group with the same owner must match or have source.
    Calls to other owners and unknown addresses do not block the group.
    Exclude addresses in disabled from the result."""
    def calls(va):
        text = rows[va]['calls']
        return {int(c, 16) for c in text.split()} if text else set()

    def done(va):  # decompiled: matched, or has source the checker re-tests
        return rows[va]['status'] == 'matched' or bool(rows[va].get('source'))

    mine = {va for va, r in rows.items() if r['owner'] == owner}
    graph = {va: calls(va) & mine for va in mine}
    result = []
    for group in components(graph):
        if all(done(va) for va in group):
            continue
        outside = set().union(*(graph[va] for va in group)) - group
        if all(done(c) for c in outside):
            result += [rows[va] for va in group if not done(va)]
    return sorted((r for r in result if int(r['va'], 16) not in disabled), key=_by_size)


def line(r):
    return ' '.join((r['va'], r['size'], r['name'] or '-', r['calls'] or '-'))


def main():
    ap = argparse.ArgumentParser(description=DESCRIPTION)
    ap.add_argument('count', nargs='?', type=int, default=20, help='maximum number to list (default: 20)')
    ap.add_argument('--claims', metavar='FILE',
                    help='markdown copy of the issue #9 Active claims table')
    ap.add_argument('--owner', default='game',
                    help="the functions to list: 'game' (default) or 'third:physics_library' for the physics library")
    args = ap.parse_args()
    rows = read_rows(FUNCTIONS_CSV)
    found = ready(rows, args.owner, disabled=disabled_addresses())
    if args.claims:
        claims = parse_claims(read_claims_file(args.claims), warn=lambda msg: print(f'warning: {msg}', file=sys.stderr))
        if not claims:
            ap.error('no address claims found (expected the Active claims table from issue #9)')
        kept = without_claims(found, claims)
        print(f'hiding {len(found) - len(kept)} of {len(found)} ready functions '
              f'in {len(claims)} claimed ranges', file=sys.stderr)
        found = kept
    if not found:
        print(f'no unwritten functions are ready for {args.owner}', file=sys.stderr)
    for r in found[:args.count]:
        print(line(r))


if __name__ == '__main__':
    main()
