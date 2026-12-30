"""Build the function inventory from the retail image and library signatures.

Run python tools/inventory.py to write config/functions.csv. Existing rows
seed discovery and keep their source paths and match statuses. Start at
discover_rows() near the bottom.

Other tools use check_retail() to verify the image, read_rows() and
write_rows() for the CSV and in_scope_owner() to select functions.
"""
import argparse
import csv
import hashlib
import json
import os
import re
from collections import Counter

from capstone import CS_ARCH_X86, CS_MODE_32, Cs

import libsig
from functions import discover
from source_tree import FUNCTIONS_CSV, ROOT, retail_xbe_path, xdk_dir
from xbe import Xbe

DESCRIPTION = """Write a CSV of functions found in the retail Xbox executable (XBE)
and print counts by owner. Identifying library functions requires the Xbox SDK 5849 libraries."""

RETAIL_SHA256 = '03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d'
OWNERS_JSON = os.path.join(ROOT, 'config', 'owners.json')
COLUMNS = ['va', 'size', 'owner', 'style', 'evidence', 'name', 'object', 'calls', 'source', 'status']
SECTION_OWNERS = {'D3D': 'xdk:d3d8', 'XPP': 'xdk:xapi', 'DSOUND': 'xdk:dsound', 'WMADEC': 'xdk:wmadec',
                  'XONLINE': 'xdk:xonline', 'XNET': 'xdk:xnet'}
# Use section names because XBE flags mark some data sections executable too.
CODE_SECTIONS = {'.text', *SECTION_OWNERS}


def check_retail(path):
    with open(path, 'rb') as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    if digest != RETAIL_SHA256:
        raise SystemExit(f'{path} is not the retail XBE this project matches '
                         f'(sha256 {digest}, expected {RETAIL_SHA256})')


def function_name(signature):
    """The function's name in the contributor's own SDK library, else ''."""
    return signature.name if signature else ''


def owner(section, lib_hit):
    """Return the section's owner. In .text use the matching library name, or None if undecided."""
    if section.startswith('BINK'):
        return 'third:bink'
    if section != '.text':
        return SECTION_OWNERS.get(section, 'xdk:' + section.lower())
    if lib_hit:
        return 'xdk:' + lib_hit
    return None

# Reject these false function starts even when an existing inventory row
# supplies the address as a seed. Each entry explains the false positive.
NOT_STARTS = {
    # inside 0x231ae9, right after its rep stosd; 16-aligned, and a few dwords in
    # the DOLBY section happen to equal it. No rule can drop it: a real function
    # can follow one that falls into it (retail 0x27b020 after 0x27ace0).
    0x231c00,
}

# Seed these starts even with an empty inventory. No call identifies them,
# and tracing follows a jump from the preceding function into each one,
# treating both bodies as a single function.
KNOWN_STARTS = {
    # 0x2382d6 jumps to it (at 0x23842b); it follows an unconditional jmp out
    # and opens by saving its own registers (push ebx ; push esi)
    0x238459: 'tail jump target of 0x2382d6',
    # 0x2b8da0 jumps to it (at 0x2b8dbf); it follows 0x2b8da0's jump table and
    # opens its own frame (sub esp, 0x6c) over its own stack arguments
    0x2b8e10: 'tail jump target of 0x2b8da0',
    # 0x2b557a ends `jmp 0x2b55ae ; ... ; ret`, and it opens a full frame
    # (push ebp ; lea ebp, [esp - 0x78] ; sub esp, 0x844)
    0x2b55ae: 'tail jump target of 0x2b557a',
}

# These [start, end) ranges hold data inside code sections. Discovery tries
# to decode gaps between functions, so exclude these addresses from both
# the seeds and the resulting rows.
DATA_RANGES = {
    # WMADEC's tables, from after 0x392447 (ends `ret 0x14` at 0x392509) to the end
    # of the section. The decoder's code reads them as data, never as code: for
    # example `mov edx, dword ptr [edi*4 + 0x392830]` at 0x38d2be, `mov esi,
    # 0x39259c` at 0x388da4 (one of a run of 16-byte strided table rows) and
    # `push 0x3929b8` at 0x390027; no call or jump from code lands inside, and
    # decoded as code the bytes are full of retf, iretd, into, in and out.
    (0x392510, 0x3a061c): 'WMADEC tables',
    # DSOUND's constants, tables and variables, from after 0x385614 (ends `ret 4`
    # at 0x385743) to the end of the section. Its code reads and writes them, for
    # example `cmp dword ptr [0x386b0c], 0` at 0x37a154, `inc dword ptr
    # [0x386b34]` at 0x379cd8 and `fmul qword ptr [0x385760]` at 0x37a058, and
    # calls through a pointer table in them (`call dword ptr [0x3871cc]` at
    # 0x379dc0); no direct call or jump lands inside.
    (0x385748, 0x387384): 'DSOUND data',
    # XNET's tables, from after 0x3dffcc (ends `ret 0x10` at 0x3e0127, then int3
    # padding) to the end of the section: runs of 0xff, a zero-filled block and
    # byte tables, read by `cmp esi, dword ptr [0x3e02e8]` at 0x3d9907 and `push
    # 0x3e0190` at 0x3a4165; no call or jump lands inside.
    (0x3e0130, 0x3e0400): 'XNET tables',
    # D3D's tables, from after 0x403400 (ends `ret 8` at 0x40395e, then its jump
    # table to 0x4039cc and int3 padding) to the end of the section's raw data.
    # Read by `cmp eax, dword ptr [ecx*4 + 0x4039e8]` at 0x3fd840 and `fmul dword
    # ptr [eax*4 + 0x404238]` at 0x3fd756, and called through as pointers (`call
    # dword ptr [0x403af8]` at 0x3f937e); no direct call or jump lands inside.
    (0x4039d0, 0x404dc4): 'D3D tables',
    # XPP: the dword 0xff and zero padding in front of 0x408940 (push ebp ;
    # mov ebp, esp); nothing refers to it
    (0x408933, 0x408940): 'padding before 0x408940',
}


def in_data(va):
    """Whether va lies in one of DATA_RANGES."""
    return any(start <= va < end for start, end in DATA_RANGES)


EH_MAX_SIZE = 32
MIN_HANDLER_THUNKS = 8


def _jmp_target(instructions):
    """Return the final direct jump target of a candidate exception stub, else None.

    Accept two to six instructions within EH_MAX_SIZE bytes. A return or
    a frame prologue (push ebp) rules out the stub.
    """
    if not 2 <= len(instructions) <= 6 or sum(i.size for i in instructions) > EH_MAX_SIZE:
        return None
    last = instructions[-1]
    if last.mnemonic != 'jmp' or not last.op_str.startswith('0x'):
        return None
    if any(i.mnemonic.startswith('ret') or (i.mnemonic == 'push' and i.op_str == 'ebp') for i in instructions):
        return None
    return int(last.op_str, 16)


def eh_thunk_target(instructions):
    """T for exactly `mov eax, imm32; jmp T` (a candidate __ehhandler thunk), else None."""
    target = _jmp_target(instructions)
    if (target is not None and len(instructions) == 2 and instructions[0].mnemonic == 'mov'
            and re.fullmatch(r'eax, 0x[0-9a-f]+', instructions[0].op_str)):
        return target
    return None


def is_eh_stub(instructions, handlers):
    """Return True for a compiler exception-handling stub.

    Match a handler thunk (mov eax, imm32 followed by a jump to a known
    handler) or an unwind funclet. The latter starts with an ebp-relative
    lea or mov into ecx or eax. Only lea, mov or add into those registers
    may follow before the final direct jump. This excludes this-adjustors
    that begin with add ecx, N.
    """
    if eh_thunk_target(instructions) in handlers:
        return True
    if _jmp_target(instructions) is None:
        return False
    body = instructions[:-1]
    first = body[0]
    if first.mnemonic not in ('lea', 'mov') or '[ebp' not in first.op_str:
        return False
    return all(i.mnemonic in ('lea', 'mov', 'add') and i.op_str.split(',')[0] in ('ecx', 'eax') for i in body)


def fill_from_neighbors(rows):
    """Fill missing owners in place, with rows in address order.

    Use the nearest known owner on each side. If both agree, use that
    owner. Otherwise use 'game'. Skip 'eh' rows in both directions and
    leave their owners unchanged.
    """
    decided = [None if r['owner'] == 'eh' else r['owner'] for r in rows]
    following = [None] * len(rows)
    nxt = None
    for i in range(len(rows) - 1, -1, -1):
        following[i] = nxt
        nxt = decided[i] if decided[i] is not None else nxt
    prev = None
    for i, row in enumerate(rows):
        if decided[i] is not None:
            prev = decided[i]
        elif row['owner'] is None:
            row['owner'] = prev if prev and prev == following[i] else 'game'


def load_owners(path):
    """config/owners.json: where Bungie's code ends, and explicit owner ranges ({} if absent)."""
    if not os.path.exists(path):
        return {}
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def library_hits(lib_hits, game_end):
    """The library signature hits in .text at or above game_end. The SDK's
    libraries link after the game's objects, so a hit below it is a small game
    function whose bytes happen to equal a library function's (retail 0x22ec84
    matches CTcpSocket::HasConnectedChild, 0x22cced std::locale::facet's
    deleting destructor); it says nothing about owner or name."""
    return {va: sig for va, sig in lib_hits.items() if va >= game_end}


def apply_owners(rows, owners, text_range):
    """Applies config/owners.json last: .text rows ('game' only) at or above
    game_end become 'other:library', then each explicit range sets its owner."""
    if 'game_end' in owners:
        end, (low, high) = int(owners['game_end'], 16), text_range
        for row in rows:
            if row['owner'] == 'game' and max(end, low) <= int(row['va'], 16) < high:
                row['owner'] = 'other:library'
    for r in owners.get('ranges', []):
        start, stop = int(r['start'], 16), int(r['end'], 16)
        for row in rows:
            if start <= int(row['va'], 16) < stop:
                row['owner'] = r['owner']


def style(before, start, first):
    """Estimate the compiler's optimization goal and return (style, evidence).

    A 16-byte-aligned start after int3 padding suggests speed. An unaligned
    start without padding suggests size. The first two instructions supply
    evidence of a frame pointer but do not decide the style.
    """
    a16 = start % 16 == 0
    pad = before[-1:] == b'\xcc'
    ebp = (len(first) >= 2 and first[0].mnemonic == 'push' and first[0].op_str == 'ebp'
           and first[1].mnemonic == 'mov' and first[1].op_str == 'ebp, esp')
    evidence = [name for name, on in (('a16', a16), ('pad', pad), ('ebp', ebp), ('packed', not a16 and not pad)) if on]
    kind = 'speed' if a16 and pad else 'size' if not a16 and not pad else 'unknown'
    return kind, ' '.join(evidence)


PHYSLIB = 'third:physics_library'


def in_scope_owner(owner):
    """Owners the decompilation covers: the game, the SDK libraries it was
    linked with, 'other:library', and the physics library, which must act exactly as retail's. The
    exception-handling stubs and the other third-party libraries (Bink, which
    a port replaces) are left out."""
    return owner != 'eh' and (not owner.startswith('third:') or owner == PHYSLIB)


def read_rows(path):
    """Read CSV rows keyed by integer virtual address. Return {} if the file is absent."""
    if not os.path.exists(path):
        return {}
    with open(path, newline='', encoding='utf-8') as f:
        return {int(r['va'], 16): r for r in csv.DictReader(f)}


def write_rows(path, rows):
    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    with open(path, 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, COLUMNS, lineterminator='\n')
        w.writeheader()
        w.writerows(rows)


def check_unique(rows):
    seen = set()
    for row in rows:
        if row['va'] in seen:
            raise SystemExit(f"duplicate inventory row for {row['va']}")
        seen.add(row['va'])


def merge(new_rows, old_rows):
    """Restore source and status by address from read_rows(). Modify and return new_rows."""
    for row in new_rows:
        old = old_rows.get(int(row['va'], 16))
        if old:
            row['source'], row['status'] = old['source'], old['status']
    return new_rows


def discover_rows(args, image, old_rows):
    """Return inventory rows in address order and the set of likely frame handler addresses.

    Seed discovery with old_rows from read_rows(). Use the SDK libraries
    under args.xdk and the owner overrides in args.owners. A jump target
    needs at least MIN_HANDLER_THUNKS candidate thunks to qualify as a handler.
    """
    md = Cs(CS_ARCH_X86, CS_MODE_32)

    owners = load_owners(args.owners)
    game_end = int(owners.get('game_end', '0'), 16)
    rows = []
    stubs = {}
    for section in image.sections:
        if section.name not in CODE_SECTIONS and not (section.name.startswith('BINK') and section.name != 'BINKDATA'):
            continue
        seeds = {va for va in old_rows.keys() | KNOWN_STARTS.keys() if not in_data(va)}
        found = discover(image, seeds=seeds, section=section, not_starts=NOT_STARTS)
        found = {va: fn for va, fn in found.items() if not in_data(va)}
        lib_hits = {}
        if section.name == '.text':
            lib_hits = library_hits(
                libsig.find_in_dir(os.path.join(args.xdk, 'lib'), image.section_bytes(section), section.va), game_end)
        for fn in found.values():
            before = image.read(fn.start - 1, 1) if fn.start > section.va else b''
            first = list(md.disasm(image.read(fn.start, 16), fn.start, 2))
            kind, evidence = style(before, fn.start, first)
            signature = lib_hits.get(fn.start)
            who = owner(section.name, signature and signature.library)
            if who is None and fn.end - fn.start <= EH_MAX_SIZE:
                stubs[fn.start] = list(md.disasm(image.read(fn.start, fn.end - fn.start), fn.start))
            rows.append(dict(
                va=f'{fn.start:08x}', size=str(fn.end - fn.start), owner=who,
                style=kind, evidence=evidence, name=function_name(signature), object='',
                calls=' '.join(f'{c:08x}' for c in sorted(fn.calls | fn.tail_jumps)),
                source='', status='todo'))
    thunk_targets = Counter(t for t in map(eh_thunk_target, stubs.values()) if t is not None)
    handlers = {t for t, n in thunk_targets.items() if n >= MIN_HANDLER_THUNKS}
    for row in rows:
        if row['owner'] is None and is_eh_stub(stubs.get(int(row['va'], 16), []), handlers):
            row['owner'] = 'eh'
    rows.sort(key=lambda r: r['va'])
    check_unique(rows)
    fill_from_neighbors(rows)
    text = image.section('.text')
    apply_owners(rows, owners, (text.va, text.va + text.vsize))
    return rows, handlers


def main():
    ap = argparse.ArgumentParser(description=DESCRIPTION,
                                 epilog='For example, run python3 tools/inventory.py --out build/functions.csv')
    ap.add_argument('--xbe', default=retail_xbe_path(), help='retail executable (RETAIL_XBE or orig/default.xbe)')
    ap.add_argument('--xdk', default=xdk_dir(), help="SDK's xbox folder (XDK_DIR or sdk/xbox)")
    ap.add_argument('--out', default=FUNCTIONS_CSV,
                    help='CSV to write or update (default: config/functions.csv)')
    ap.add_argument('--owners', default=OWNERS_JSON, help='owner overrides (default: config/owners.json)')
    args = ap.parse_args()

    try:
        check_retail(args.xbe)
        image = Xbe(args.xbe)
    except FileNotFoundError:
        ap.exit(2, f'Retail XBE "{args.xbe}" not found (set RETAIL_XBE or pass --xbe with its path).\n')

    libraries = [os.path.join(args.xdk, 'lib', name + '.lib') for name in libsig.COFF_LIBRARIES]
    for path in libraries:
        try:
            os.stat(path)
            break
        except FileNotFoundError:
            continue
    else:
        ap.exit(2, f'No SDK libraries found, including "{libraries[0]}" '
                   "(set XDK_DIR or pass --xdk with the SDK's xbox folder).\n")

    old_rows = read_rows(args.out)
    rows, handlers = discover_rows(args, image, old_rows)
    write_rows(args.out, merge(rows, old_rows))
    counts = Counter(r['owner'] for r in rows)
    print('frame handlers:', ' '.join(f'{h:08x}' for h in sorted(handlers)))
    print(f'{len(rows)} functions:', ', '.join(f'{k} {v}' for k, v in sorted(counts.items())))


if __name__ == '__main__':
    main()
