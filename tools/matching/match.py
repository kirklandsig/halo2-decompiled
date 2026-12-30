"""Build and compare a small group of functions in isolation.

Run python tools/matching/match.py "FLAGS" SOURCE -- SYMBOL=VA.
Quote each group of compiler flags. SYMBOL is a decorated linker name
and VA is a hexadecimal retail address. One source must define entry().

Prints match counts and differences and leaves objects, a map and an
image in build/match/. Use tools/check.py to check the project sources.
"""
import itertools
import os
import sys
from pathlib import Path

from capstone import CS_ARCH_X86, CS_MODE_32, Cs
from capstone import x86

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from build import run_tool
from linkmap import LinkMap
from pe import Pe
from xbe import ROOT, Xbe, retail_xbe_path, xdk_dir

USAGE = """usage: match.py [-h] "FLAGS" SOURCE ... [-- SYMBOL=VA ...]

Build a small set of sources and compare selected functions with the retail
Xbox executable (XBE). Print match counts and show differences side by side.

Quote each group of compiler flags. It applies to all sources that follow
until the next group. Supply the callers and define extern "C" int entry(void).
The linker uses /LTCG without the C runtime and writes to build/match/.

After --, give each function's decorated linker name and hexadecimal retail
address as SYMBOL=VA. The comparison ignores relocations and the last four
bytes of direct calls and jumps at least five bytes long that leave both
functions. Use tools/check.py for the whole project.

Requires Capstone, the Xbox SDK 5849 (XDK_DIR, default sdk/xbox) and the
retail XBE (RETAIL_XBE, default orig/default.xbe). Linux and macOS also
need Wine. Use -h or --help to print this help.

Example
  python3 tools/matching/match.py "/O2 /Gr" tools/matching/first_match/crc.cpp \
tools/matching/first_match/crc_callers.cpp -- "?crc32_build_table@@YIXPAK@Z=163c00"
"""

OUT = os.path.join(ROOT, 'build', 'match')
MAX_FUNCTION = 0x4000  # maximum bytes to disassemble from one function's entry

md = Cs(CS_ARCH_X86, CS_MODE_32)
md.detail = True


def function(read, va):
    """Estimate the function's extent from bytes supplied by read(va, size).

    Return instructions up to and including the first ret or jmp that
    reaches or passes every direct jump target seen within the scan window.
    Stop before an int3 padding instruction."""
    out, reach = [], va
    for ins in md.disasm(read(va, MAX_FUNCTION), va):
        if ins.mnemonic == 'int3':
            break
        out.append(ins)
        if ins.mnemonic.startswith('j') and ins.operands[0].type == x86.X86_OP_IMM:
            if va <= ins.operands[0].imm < va + MAX_FUNCTION:
                reach = max(reach, ins.operands[0].imm)
        if ins.mnemonic in ('ret', 'jmp') and ins.address >= reach:
            break
    return out


def is_branch(ins):
    """Whether ins is a call or jump with a direct target address."""
    return (ins.mnemonic.startswith('j') or ins.mnemonic == 'call') and ins.operands[0].type == x86.X86_OP_IMM


def leaves(ins, body):
    """Whether a branch goes outside its function."""
    return not body[0].address <= ins.operands[0].imm <= body[-1].address


def same_bytes(x, y, ours, retail, fixups):
    """Compare instruction x in ours with instruction y in retail.

    Ignore four bytes on both sides at each base relocation in our image.
    When both instructions branch outside their bodies, ignore the final
    four bytes of a branch at least five bytes long. Short jumps keep
    their displacement."""
    bx, by = bytearray(x.bytes), bytearray(y.bytes)
    if len(bx) != len(by):
        return False
    for k in range(len(bx)):
        if x.address + k in fixups:
            bx[k:k + 4] = by[k:k + 4] = bytes(4)
    if is_branch(x) and is_branch(y) and leaves(x, ours) and leaves(y, retail) and len(bx) >= 5:
        bx[-4:] = by[-4:] = bytes(4)
    return bx == by


def text(ins, body):
    """The instruction, with branch targets inside the function shown as
    offsets from its start."""
    if is_branch(ins) and not leaves(ins, body):
        return f'{ins.mnemonic} +{ins.operands[0].imm - body[0].address:#x}'
    return f'{ins.mnemonic} {ins.op_str}'


def compare(name, ours, retail, fixups):
    """Print the verdict for name and list both bodies side by side on a
    difference. Return True if every instruction matches under same_bytes."""
    oks = [same_bytes(x, y, ours, retail, fixups) for x, y in zip(ours, retail)]
    same = len(ours) == len(retail) and all(oks)
    print(f'{"MATCH" if same else "DIFF "}  {name} ({len(ours)} instructions, retail {len(retail)})')
    if not same:
        for x, y, ok in itertools.zip_longest(ours, retail, oks):
            a = text(x, ours) if x is not None else ''
            b = text(y, retail) if y is not None else ''
            print(f'  {"  " if ok else "!!"} {a:<44} | {b}')
    return same


def main():
    args = sys.argv[1:]
    split = args.index('--') if '--' in args else len(args)
    if '-h' in args[:split] or '--help' in args[:split]:
        print(USAGE, end='')
        return
    builds, flags = [], None
    for arg in args[:split]:
        if arg.lower().endswith(('.c', '.cpp')):
            if flags is None:
                sys.exit(USAGE)
            builds.append((os.path.abspath(arg), flags))
        else:
            flags = arg.split()
    wanted = [arg.rsplit('=', 1) for arg in args[split + 1:]]
    if not builds:
        sys.exit(USAGE)
    stems = [os.path.splitext(os.path.basename(source))[0] for source, _ in builds]
    objects = [f'{s}.obj' for s in stems]
    stem = stems[0]
    xdk = xdk_dir()
    os.makedirs(OUT, exist_ok=True)
    for (source, cflags), obj in zip(builds, objects):
        run_tool('CL.Exe', ['/c', '/GL', *cflags, source, f'/Fo{obj}'], OUT, xdk)
    run_tool('Link.Exe', ['/LTCG', '/NODEFAULTLIB', '/ENTRY:entry', '/SUBSYSTEM:CONSOLE', '/MAP', '/FIXED:NO',
                          f'/OUT:{stem}.exe', *objects], OUT, xdk)

    symbols = {s.name: s.va for s in LinkMap.read(os.path.join(OUT, stem + '.map')).symbols}
    test = Pe(os.path.join(OUT, stem + '.exe'))
    retail = Xbe(retail_xbe_path())

    matched = 0
    for name, va in wanted:
        if name not in symbols:
            print(f'GONE   {name} (inlined or removed)')
            continue
        matched += compare(name, function(test.read, symbols[name]), function(retail.read, int(va, 16)),
                           test.fixups)
    print(f'{matched}/{len(wanted)} match')
    sys.exit(matched != len(wanted))


if __name__ == '__main__':
    main()
