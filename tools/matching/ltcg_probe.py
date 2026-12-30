"""Look for custom calling conventions that suggest link-time code generation (LTCG).

Run python tools/matching/ltcg_probe.py FILE to count direct call targets
that read nonstandard argument registers on entry.
"""
import argparse
import collections
import sys
from pathlib import Path

from capstone import CS_ARCH_X86, CS_MODE_32, Cs
from capstone import x86

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from xbe import load

WATCH = {'eax', 'ebx', 'esi', 'edi'}
PARTS = {'al': 'eax', 'ah': 'eax', 'ax': 'eax', 'bl': 'ebx', 'bh': 'ebx', 'bx': 'ebx',
         'si': 'esi', 'di': 'edi'}


def entry_register_args(md, code, va):
    """Return the watched registers read before any write by the first
    instruction that qualifies, or an empty set.

    Use the Capstone disassembler md to inspect up to 40 instructions
    from va. Stop at data, a return, a call or a jump. Ignore reads from
    pushes and self-XORs so register saves and zeroing do not count as
    evidence of incoming arguments."""
    written = set()
    for n, ins in enumerate(md.disasm(code, va)):
        if (n >= 40 or ins.id == 0  # data, not an instruction
                or ins.mnemonic in ('ret', 'call') or ins.mnemonic.startswith('j')):
            break
        # Count access to part of a register, such as al, as access to eax.
        read, write = ({PARTS.get(name, name) for name in map(md.reg_name, regs)}
                       for regs in ins.regs_access())
        ops = ins.operands
        zeroing = (ins.mnemonic == 'xor' and len(ops) == 2 and ops[0].type == ops[1].type == x86.X86_OP_REG
                   and ops[0].reg == ops[1].reg)
        if ins.mnemonic == 'push' or zeroing:
            read = set()
        used = (read & WATCH) - written
        if used:
            return used
        written |= write
    return set()


def main():
    ap = argparse.ArgumentParser(
        description='Count direct call targets that read unusual argument registers on entry, '
                    'a sign of link-time code generation. This needs the Xbox executable (XBE) but no SDK.',
        epilog='For example, run python3 tools/matching/ltcg_probe.py orig/default.xbe')
    ap.add_argument('xbe', help='path to the Xbox executable')
    args = ap.parse_args()
    xbe = load(args.xbe)
    text = xbe.section('.text')
    code = xbe.section_bytes(text)
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    md.skipdata = True

    # the sweep needs no operand detail, and is much faster without it
    targets = set()
    for _, _, mnemonic, op_str in md.disasm_lite(code, text.va):
        if mnemonic == 'call' and op_str.startswith('0x'):
            target = int(op_str, 16)
            if text.va <= target < text.va + text.vsize:
                targets.add(target)

    examples = collections.defaultdict(list)
    users = 0
    for target in sorted(targets):
        off = target - text.va
        # Limit the entry scan to the first 200 bytes of each target.
        used = entry_register_args(md, code[off:off + 200], target)
        users += bool(used)
        for r in used:
            examples[r].append(target)
    print(f'direct call targets in .text: {len(targets)}')
    # Each target counts once even if its first qualifying read uses several registers.
    pct = 100 * users / len(targets) if targets else 0
    print(f'reading eax/ebx/esi/edi at entry: {users} ({pct:.1f}%)')
    for r, ts in sorted(examples.items(), key=lambda item: len(item[1]), reverse=True):
        print(f'  {r}: {len(ts)}, e.g. {", ".join(hex(v) for v in ts[:3])}')


if __name__ == '__main__':
    main()
