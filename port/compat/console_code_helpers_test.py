#!/usr/bin/env python3
"""Test the console program reader and comparison helpers with synthetic data on a native Linux host.

check_program builds a small executable and supplies its instruction listing.
check_inputs runs the C tests for input generation, argument placement, return
values, memory layout and the scores used to choose a calling convention."""

import struct
import subprocess
import tempfile
from pathlib import Path
from unittest.mock import patch

import console_code_test as runner

HERE = Path(__file__).resolve().parent


def check_program(folder):
    """Read two sections and two functions, with a jump table at the end of the first function."""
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
        console = runner.console_program.Console(program, runner.same_code.Names([], []))
    assert (console.base, console.size) == (0x100000, 0x4000)
    assert console.parts == [(0x101000, 300, 80, 0), (0x102000, 400, 16, 1)]
    assert console.read_function(0x101000) == ({0x101040}, set(), 0, 2)
    assert console.works_on(0x101000) == {0x102000: 31}
    console.code[0x101040] = [(0x101040, "ret", ""), (0x101041, "ret", "0x4")]
    assert console.read_function(0x101040) == (set(), set(), 0, None)
    # Rejection keeps earlier facts and stops before the conflicting return.
    for rejected in [("call", "eax"), ("jmp", "eax"), ("hlt", ""), ("mov", "fs:0x102001")]:
        console.code[0x101040] = [(0x101040 + i, *instruction) for i, instruction in enumerate(
            [("mulss", "[0x10201f]"), ("ret", "0x4"), rejected, ("ret", "")])]
        assert console.read_function(0x101040) == (None, {(0x102000, 31)}, 1, 1)


def check_inputs(folder):
    """Compare float arguments and the first and last block words for consecutive input numbers."""
    program = folder / "inputs"
    subprocess.run(["clang", "-O2", "-no-pie", "-Wno-pointer-to-int-cast", "-Wno-int-to-pointer-cast",
                    HERE / "console_code/input_test.c", "-lm", "-o", program], check=True)
    assert subprocess.check_output([program], text=True).splitlines() == [
        "3d9938b0 40d38ac2 c0812ed8", "408650d0 c0a31a88 400d585c"]


if __name__ == "__main__":
    build = HERE.parents[1] / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as scratch:
        check_program(Path(scratch))
        check_inputs(Path(scratch))
    print("PASS console sections, calls, globals, generated inputs, result words and scores")
