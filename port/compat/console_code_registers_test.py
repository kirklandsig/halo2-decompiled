#!/usr/bin/env python3
"""Test how the comparison with the console's code finds the registers that a function takes (console_code/registers.py).

    python3 port/compat/console_code_registers_test.py

Each row of FUNCTIONS is a small function in the forms that the console's compiler writes. They are assembled and
disassembled like the console's program. Needs clang and GNU's objcopy, objdump and nm. No game data."""

import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path[:0] = [str(Path(__file__).parent), str(Path(__file__).parent / "console_code")]
import console_program                                    # noqa: E402
from registers import Registers, bits                     # noqa: E402

# Loop padding leaves both registers unchanged. Use bytes to keep the zero displacements in the disassembly.
LEA_EBX = ".byte 0x8d, 0x5b, 0"         # lea ebx,[ebx+0]
LEA_ESI = ".byte 0x8d, 0x74, 0x26, 0"   # lea esi,[esi+eiz*1+0] (eiz means no index)

# name: (what the row shows, the code, the registers that the function takes)
FUNCTIONS = {
    "sum": ("what is read before it is written is taken", "add eax, ecx; mov edx, 1; add eax, edx; ret", "eax ecx"),
    "either": ("on every way through the function", "test ecx, ecx; je 1f; mov eax, edx; 1: xor eax, eax; ret", "ecx edx"),
    "number": ("a float in a vector register too", "movss xmm1, [esp + 4]; mulss xmm1, xmm2; ret", "xmm2"),
    "fill": ("filling memory takes a value and no source", "mov ecx, 8; rep stosd; ret", "eax edi"),
    "fill_one": ("one step of it takes no count", "stosd; ret", "eax edi"),
    "copy": ("copying memory takes a source and no value", "mov ecx, 8; rep movsd; ret", "esi edi"),
    "copy_one": ("one step of it takes no count", "movsd; ret", "esi edi"),
    "compare": ("comparing memory takes no value", "mov ecx, 8; repe cmpsb; ret", "esi edi"),
    "search": ("looking for a value takes it", "mov ecx, 8; repne scasb; ret", "eax edi"),
    "read_one": ("reading memory a step at a time takes no value", "lodsd; ret", "esi"),
    "divide": ("a multiplication by one operand gives edx, and a division by a constant goes by that",
               "mov eax, 0x66666667; imul ecx; sar edx, 2; mov eax, edx; ret", "ecx"),
    "multiply": ("it takes eax", "imul dword ptr [esp + 4]; ret", "eax"),
    "flags": ("the flags of a comparison of floats are written to eax", "ucomiss xmm0, xmm1; lahf; test ah, 0x44; ret",
              "xmm0 xmm1"),
    "borrow": ("a register less itself is the borrow alone", "cmp ecx, 1; sbb eax, eax; ret", "ecx"),
    "padding": ("bytes in front of a loop read nothing",
                f"mov edi, edi; {LEA_EBX}; {LEA_ESI}; 1: dec ecx; jne 1b; ret", "ecx"),
    "saves": ("a register that is put back was saved and not taken",
              "push esi; mov esi, [esp + 8]; mov eax, [esi]; pop esi; ret", ""),
    "room": ("a push at the start can make room", "push ecx; mov eax, [esp + 8]; mov [esp], eax; pop ecx; ret", ""),
    "room_in_frame": ("a push can reserve space after the stack frame is set up",
                      "push ebp; mov ebp, esp; push ecx; mov eax, [ebp + 8]; mov [ebp - 4], eax; leave; ret", ""),
    "hands_field": ("a push from memory takes its address, at the start too",
                    "push dword ptr [ecx + 4]; call first_stack_argument; ret", "ecx"),
    "hands_over": ("push passes ecx to the call even though pop writes ecx afterwards",
                   "xor eax, eax; push ecx; call first_stack_argument; pop ecx; ret", "ecx"),
    "hands_eax": ("a push of eax at the start hands it over",
                  "push eax; xor eax, eax; call first_stack_argument; ret", "eax"),
    "hands_kept": ("one that is never put back is handed on at the start too",
                   "push esi; call first_stack_argument; ret", "esi"),
    "first_stack_argument": ("a function that takes no register", "mov eax, [esp + 4]; ret 4", ""),
    "calls": ("what a called function takes is taken", "mov eax, 1; call sum; ret", "ecx"),
}


def assembled(folder):
    """Return the code of FUNCTIONS as registers.py wants it, {start: [(address, instruction, operands)]}, and where each
    function starts, {name: address}."""
    source, program = folder / "functions.s", folder / "functions"
    source.write_text(".intel_syntax noprefix\n" + "".join(
        ".globl %s\n%s:\n%s\n" % (name, name, code.replace("; ", "\n")) for name, (_, code, _) in FUNCTIONS.items()))
    subprocess.run(["clang", "--target=i686-linux-gnu", "-nostdlib", "-static", "-Wl,-Ttext=0x8100000,-e,0", str(source),
                    "-o", str(program)], check=True)
    symbols = subprocess.run(["nm", str(program)], capture_output=True, text=True, check=True).stdout
    starts = {name: int(address, 16) for address, name in re.findall(r"^(\w+) T (\w+)$", symbols, re.M)
              if name in FUNCTIONS}
    subprocess.run(["objcopy", "--strip-all", str(program)], check=True)      # (the console's program has no names either)
    code = {start: [] for start in starts.values()}
    for address, word, operands in console_program.instructions(program):
        code[max(start for start in code if start <= address)].append((address, word, operands))
    return code, starts


def main():
    """Print a line for each function of FUNCTIONS. Return 1 if one is found to take other registers than its row says."""
    with tempfile.TemporaryDirectory() as folder:
        code, starts = assembled(Path(folder))
    registers, failed = Registers(code), 0
    for name, (what, _, taken) in FUNCTIONS.items():
        found = registers.taken_by(starts[name])
        good = found == bits(taken)
        failed += not good
        print("%s %s: %s%s" % ("ok  " if good else "FAIL", name, what,
                               "" if good else " (0x%x and not %s)" % (found, taken or "none")))
    print("the registers of a function: %d of %d are right" % (len(FUNCTIONS) - failed, len(FUNCTIONS)))
    return int(bool(failed))


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
