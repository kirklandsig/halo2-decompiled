"""Disassemble one function from the retail XBE. Give its hexadecimal
start address from config/functions.csv. The listing identifies direct
calls and jumps from the inventory and prints recognized switch tables
as data (``dd`` for addresses, ``db`` for byte indices).

    python tools/disasm.py <va>
"""
import argparse
import struct

from capstone import x86

from functions import CodeSlice, MAX_BODY, is_switch_jump, switch_tables
from inventory import check_retail, read_rows
from source_tree import FUNCTIONS_CSV, retail_xbe_path
from xbe import load


def _remember(tables, found, after):
    """Append newly found tables at or beyond after, the address just past
    the jump. The listing has already decoded any earlier bytes."""
    known = {start for start, _, _ in tables}
    for start, width, count in found:
        if width > 0 and count > 0 and start >= after and start not in known:
            tables.append((start, width, count))


def _cover(tables, addr):
    """Return (table start, entry width in bytes) for addr, or None."""
    for start, width, count in tables:
        if start <= addr < start + width * count:
            return start, width
    return None


def _note(rows, va):
    callee = rows.get(va)
    if not callee:
        return ''
    return f"   ; {callee['name'] or callee['va']} [{callee['status']}]"


def _table_entry(data, addr, off, hit, rows):
    """Return (listing line, bytes consumed) for the table found by _cover.

    addr is the retail address and off is its offset in data. Format a
    complete, aligned four-byte entry as dd. Format one byte as db for
    index tables, incomplete entries or offsets inside an entry.
    """
    start, width = hit
    note = '   ; jump table' if addr == start else ''
    if width == 4 and (addr - start) % 4 == 0 and off + 4 <= len(data):
        value, = struct.unpack_from('<I', data, off)
        return f'  {addr:08x}  dd 0x{value:x}{note}{_note(rows, value)}', 4
    return f'  {addr:08x}  db 0x{data[off]:02x}{note}', 1


def listing(data, va, rows):
    """Lines of the disassembly of ``data``, which begins at ``va``.

    ``rows`` is the inventory (``{address: row}``), used to name direct calls
    and jumps. A switch's label table and byte index table, the ones
    ``functions.switch_tables`` would attach to this function, print as
    ``dd`` and ``db``. MSVC lays those tables after the jump that reads them;
    a table that sits before its jump is still disassembled as code.
    """
    code = CodeSlice(data, va)
    tables, lines, block = [], [], []
    off = 0
    while off < len(data):
        addr = va + off
        hit = _cover(tables, addr)
        if hit:
            line, size = _table_entry(data, addr, off, hit, rows)
            lines.append(line)
            off += size
            block = []
            continue
        ins = code.at(addr)
        if ins is None:
            lines.append(f'  {addr:08x}  .byte 0x{data[off]:02x}')
            off += 1
            block = []
            continue
        block.append(ins)
        note = ''
        op = ins.operands[0] if ins.operands else None
        if ins.mnemonic in ('call', 'jmp') and op is not None and op.type == x86.X86_OP_IMM:
            note = _note(rows, op.imm)
        if ins.mnemonic == 'jmp' and op is not None and is_switch_jump(code, op):
            # Keep conditional branches in block, as functions._descend does.
            # switch_tables needs the cmp/ja bound and any movzx index load
            # that precede the jump.
            valid = lambda t: code.inside(t) and t - va <= MAX_BODY
            _remember(tables, switch_tables(code, block, ins, valid), addr + ins.size)
            block = []
        elif ins.mnemonic in ('jmp', 'ret', 'int3', 'hlt'):
            block = []
        lines.append(f'  {addr:08x}  {ins.mnemonic} {ins.op_str}{note}')
        off += ins.size
    return lines


def main():
    ap = argparse.ArgumentParser(description='Disassemble one function from the retail XBE.')
    ap.add_argument('va', help='hexadecimal start address from config/functions.csv')
    args = ap.parse_args()
    try:
        va = int(args.va, 16)
    except ValueError:
        raise SystemExit(f'{args.va!r} is not a hexadecimal retail address')
    rows = read_rows(FUNCTIONS_CSV)
    row = rows.get(va)
    if row is None:
        raise SystemExit(f'{va:#x} is not a function start in config/functions.csv')
    path = retail_xbe_path()
    try:
        check_retail(path)
    except FileNotFoundError:
        ap.exit(2, f'Retail XBE "{path}" not found (set RETAIL_XBE to the executable path).\n')
    image = load(path)
    print(f"{row['va']} size {row['size']} {row['owner']} {row['style']} ({row['evidence']}) {row['name'] or '-'}")
    for line in listing(image.read(va, int(row['size'])), va, rows):
        print(line)


if __name__ == '__main__':
    main()
