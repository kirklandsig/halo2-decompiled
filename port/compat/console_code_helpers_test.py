#!/usr/bin/env python3
"""Test two parts of the comparison with the console's code (console_code_test.py) on made-up data, on any Linux PC.

    python3 port/compat/console_code_helpers_test.py

check_program tests how the console's program is read (console_code/console_program.py). It writes a small executable
and gives the reader a listing of its instructions.
check_inputs runs console_code/input_test.c: how inputs are made up, where arguments and variables lie, what a function
returns, and the scores by which a calling convention is chosen.
Needs clang. A check that fails ends the program with its traceback."""

import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from unittest.mock import patch

import console_code_test as comparison
from registers import Registers, bits

HERE = Path(__file__).resolve().parent


def check_program(folder):
    """Read a program with two sections and two functions, the first of which ends in a jump table.
    Then change the second function's code in many ways and look at what the reader finds out about it."""
    program = folder / "sample.exe"
    data = bytearray(512)
    # Lay out a 32-bit Portable Executable independently of the reader.
    pe_pointer = 0x3c
    pe = 64
    section_count, optional_size = pe + 6, pe + 20
    optional, optional_bytes = pe + 24, 112
    image_base, image_size = optional + 28, optional + 56
    struct.pack_into("<I", data, pe_pointer, pe)
    struct.pack_into("<H", data, section_count, 2)
    struct.pack_into("<H", data, optional_size, optional_bytes)
    struct.pack_into("<I", data, image_base, 0x100000)
    struct.pack_into("<I", data, image_size, 0x4000)
    # A section record: the name, the bytes in memory, the address, the bytes in the file, their place in it, and the flags.
    # The first section has file padding. The writable second section has a zero-filled tail.
    sections = optional + optional_bytes
    section = struct.Struct("<8x4I12xI")
    section.pack_into(data, sections, 80, 0x1000, 96, 300, 0x60000000)
    section.pack_into(data, sections + section.size, 32, 0x2000, 16, 400, 0xc0000000)
    program.write_bytes(data)
    program.with_suffix(".map").write_text(
        "0001:00000000 first 00101000 f\n0001:00000040 second 00101040 f\n0002:00000000 value 00102000 \n")
    listing = """101000:\tcall 0x101040
101005:\tjne 0x101000
101007:\tjmp [eax*4+0x101020]
101010:\tret 0x8
101020:\thlt
101040:\tmulss xmm0,[0x10201f]
101048:\tret
"""
    with patch.object(subprocess, "run", return_value=subprocess.CompletedProcess([], 0, listing)):
        console = comparison.console_program.Console(program, comparison.same_code.Names([], []))
    assert (console.base, console.size) == (0x100000, 0x4000)
    # A part is its address, its place in the file, the bytes read from there and whether it can be written.
    assert console.parts == [(0x101000, 300, 80, 0), (0x102000, 400, 16, 1)]
    # read_function returns the called functions, the variables used, how many instructions do float arithmetic and how many
    # words of the stack the return pops.
    assert console.read_function(0x101000) == ({0x101040}, set(), 0, 2)
    # works_on gives the largest byte offset named for each variable by the function or one that it calls.
    assert console.works_on(0x101000) == {0x102000: 31}
    # A direct call or jump can target address zero. Both scans must follow it.
    console.code[0] = [(0, "test", "ecx,ecx"), (1, "ret", "")]
    for word in ("call", "jmp", "jne"):
        console.code[0x101040] = [(0x101040, word, "0x0"), (0x101041, "ret", "")]
        assert console.read_function(0x101040) == ({0}, set(), 0, 0)
        assert Registers(console.code).taken_by(0x101040) == bits("ecx")
    console.code[0x101040] = [(0x101040, "ret", ""), (0x101041, "ret", "0x4")]
    assert console.read_function(0x101040) == (set(), set(), 0, None)
    # Rejection keeps earlier facts and stops before the conflicting return.
    for rejected in [("call", "eax"), ("jmp", "eax"), ("hlt", ""), ("mov", "fs:0x102001")]:
        console.code[0x101040] = [(0x101040 + i, *instruction) for i, instruction in enumerate(
            [("mulss", "[0x10201f]"), ("ret", "0x4"), rejected, ("ret", "")])]
        assert console.read_function(0x101040) == (None, {(0x102000, 31)}, 1, 1)


def check_inputs(folder):
    """Run the C tests. They print the float argument and the first and the last word of the blocks for the inputs 0 and 1.
    These must stay as noted here: other inputs could show other differences than those in console_code/known.txt."""
    program = folder / "inputs"
    subprocess.run(["clang", "-O2", "-no-pie", "-Wno-pointer-to-int-cast", "-Wno-int-to-pointer-cast",
                    HERE / "console_code/input_test.c", "-lm", "-o", program], check=True)
    assert subprocess.check_output([program], text=True).splitlines() == [
        "3d9938b0 40d38ac2 c0812ed8", "408650d0 c0a31a88 400d585c"]


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    build = HERE.parents[1] / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as scratch:
        check_program(Path(scratch))
        check_inputs(Path(scratch))
    print("PASS console sections, calls, globals, generated inputs, result words and scores")
