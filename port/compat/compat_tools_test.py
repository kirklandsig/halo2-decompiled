#!/usr/bin/env python3
"""Check the compiler layer's test drivers without running a 32-bit program. Start at main for the list.
Two checks are of the layer itself: printing_headers of stdio.h and wchar.h, and heap_wraparound of the runtime's
table of C++ allocations.

    python3 port/compat/compat_tools_test.py

Needs clang on a 64-bit Linux host with 32-bit link libraries. A check that fails ends the program with its traceback.
sampled_results runs the portable replacements for assembly alone. x86_in_c_test.py compares them with the assembly.
"""

import contextlib
import io
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from unittest.mock import patch

import game_tests
import network_limits_test
import plain_waits
import print_model
import reciprocal_test
import same_code
import start_order_test
import type_reports
import update_rate_test
import x86_in_c_test

HERE = Path(__file__).resolve().parent


def decoder_names():
    """Repeated reads and overloads count once per function name in decoders.tsv."""
    source = """void read(int n)
{
    stream_read_bit();
    read_word_string();
}
void read()
{
    read_byte_string();
}
void skip()
{
}
"""
    assert not network_limits_test.decoders("")
    assert list(network_limits_test.decoders(source)) == ["read"]


def read_only_calls():
    """A known reader can supply a wait's exit condition. A possible writer rules out the wait."""
    code = plain_waits.Code([], {"@ready"})
    assert not code.rules_out_wait("call void @llvm.assume(i1 true)")
    assert code.rules_out_wait("call void @change()")
    assert code.rules_out_wait("call void %unknown()")
    assert code.rules_out_wait("load volatile i1, ptr @flag")
    reader = "call i1 @ready()"
    loop = ["define void @wait() {", "br label %loop", "loop:", "%done = " + reader,
            "br i1 %done, label %exit, label %loop", "exit:", "ret void", "}"]
    assert plain_waits.Code(loop, code.readers).waits() == [[reader]]


def numeric_formats():
    """Scientific notation keeps the point for # and pads fractional digits and signed exponents separately."""
    # At 28 digits this double rounds up to a tie at the 18th digit.
    assert print_model.printed("%.17g", 0x3fc000061a3adff3) == "0.12500072747002341"
    assert print_model.scientific("2", 0, 0, False, "E") == "2E+000"
    assert print_model.scientific("2", -8, 0, True, "e") == "2.e-008"
    assert print_model.scientific("25", 308, 3, False, "e") == "2.500e+308"


def reciprocal_setting(folder):
    """The reciprocal test's programs must not see the caller's own choice of the table, and the caller's environment
    must stay as it is. The runtime uses the table only if the setting says "table"."""
    source = reciprocal_test.ASKS + """
#include <stdlib.h>
#include <string.h>
#include "runtime/reciprocal_blocks.h"
"""
    asks = folder / "asks"
    subprocess.run(["clang", "-iquote", HERE, "-x", "c", "-", "-o", asks], input=source, text=True, check=True)
    setting = reciprocal_test.SETTING
    with patch.dict(os.environ, {setting: "table", "KEEP": "yes"}):
        clean = reciprocal_test.without_setting()
        assert setting not in clean and clean["KEEP"] == "yes"
        assert reciprocal_test.setting_read([asks])
        assert os.environ[setting] == "table"


def printing_headers():
    """stdio.h alone, wchar.h alone and both in either order must declare the same wide printing function."""
    for headers in ("stdio", "wchar", "stdio wchar", "wchar stdio"):
        source = "".join("#include <%s.h>\n" % name for name in headers.split())
        source += "int (__cdecl *print_wide)(wchar_t *, size_t, const wchar_t *, va_list) = _vsnwprintf;\n"
        subprocess.run(["clang++", "-m32", "-fshort-wchar", "-fms-extensions", "-I", HERE, "-x", "c++",
                        "-fsyntax-only", "-"], input=source, text=True, check=True)


def heap_wraparound(folder):
    """Remove an address from the last slot of the runtime's table of blocks (runtime/operators.h).

    first and second both belong into slot 7, the last one, and zero into slot 0. So second steps over zero into slot 1.
    When first goes, second must move back to slot 7, past zero, which has to stay."""
    source = r"""
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static void port_spin_lock(volatile int *lock) { *lock = 1; }
static void port_stop(const char *message) { abort(); }
#include "runtime/operators.h"

int main(void)
{
    unsigned long long blocks[64];
    void *slots[8] = {0}, *first = NULL, *second = NULL, *zero = NULL;
    port_heap_table = slots;
    port_heap_bits = 3;
    for (int i = 0; i < 64; i++) {
        size_t home = port_heap_home(&blocks[i], port_heap_bits);
        if (home == 0)
            zero = &blocks[i];
        if (home == 7) {
            second = first;
            first = &blocks[i];
        }
    }
    assert(first && zero && second);
    assert(port_heap_note(first) && port_heap_note(zero) && port_heap_note(second));
    assert(slots[7] == first && slots[0] == zero && slots[1] == second);
    assert(port_heap_forget(first) && !port_heap_forget(first));
    assert(port_heap_find(second) == 7 && port_heap_find(zero) == 0 && !slots[1]);
    return 0;
}
"""
    program = folder / "heap"
    subprocess.run(["clang", "-O2", "-iquote", HERE, "-x", "c", "-", "-o", program], input=source, text=True, check=True)
    subprocess.run([program], check=True)


def extensionless_header(folder):
    """Changing <new> selects all game files, just as changing a .h in the same directory does."""
    before, after = folder / "before", folder / "after"
    for tree in (before, after):
        (tree / "port/compat").mkdir(parents=True)
        (tree / "port/compat/new").write_text("void *operator new(unsigned);")
    sources = ["src/slots.cpp", "src/other.cpp"]
    with patch.object(same_code, "ROOT", after):
        assert not same_code.changed_files(before, sources)
        (after / "port/compat/new").write_text("void *operator new[](unsigned);")
        assert same_code.changed_files(before, sources) == sources


def rename_limits():
    """same_code.py limits how many renames it follows and how many type letters may precede a name.
    It stops at the last allowed rename and leaves names with longer prefixes unchanged."""
    steps, letters = same_code.MAX_RENAME_STEPS, same_code.MAX_PREFIX_LENGTH
    chain = ["name_%d" % i for i in range(steps + 2)]
    names = same_code.Names([("identifier", old, new) for old, new in zip(chain, chain[1:])], [])
    assert names.word(chain[0]) == chain[steps] and names.word(chain[1]) == chain[-1]
    assert names.decorated("X" * letters + chain[1]) == "X" * letters + chain[-1]
    too_long = "X" * (letters + 1) + chain[1]
    assert names.decorated(too_long) == too_long


def constructors_and_variables(folder):
    """start_order_test.py finds the two constructors of its small 32-bit program, and names the variables that differ."""
    program = start_order_test.build_small(folder)
    image = start_order_test.Program(program, same_code.CONSTRUCTOR_PREFIX)
    assert len(image.slots) == 2
    first = next(address for address, name in image.variables if name == "first")
    assert image.differ([(first, b"a")], [(first, b"b")]) == {"first"}
    # A change on each side of a block boundary, including a final block of one byte.
    boundary = start_order_test.COMPARE_BLOCK_BYTES
    image.variables = [(boundary - 1, "left"), (boundary, "right")]
    image.starts = [boundary - 1, boundary]
    original = [(0, bytes(boundary + 1))]
    assert not image.differ(original, original)
    assert image.differ(original, [(0, bytes(boundary - 1) + b"ab")]) == {"left", "right"}

    # With only one constructor there is no other order to compare.
    for count, changes, status, message in ((1, set(), 1, "too few constructors"), (2, {"first"}, 1, "change game variables"),
                                            (2, set(), 0, "unchanged")):
        with contextlib.redirect_stdout(io.StringIO()) as output:
            assert start_order_test.report_order(changes, count) == status
        assert message in output.getvalue()


def type_checks():
    """type_reports.py tells a pointer type that it cannot read (None) from one that fits (no differences), and lists what
    differs. It reports two bool values read at one place on two rows, and a value that comes again only once."""
    function = "long __cdecl step(long)"
    assert type_reports.call_differences(function, "unreadable") is None
    assert type_reports.call_differences(function, "void (*)(long)") == []
    assert type_reports.call_differences(function, "long (*)(char)") == ["parameter 1 long as char"]
    read = "port runtime: bool read at f:4 holds 0x%s: true on the console\n"
    rows = list(type_reports.report_bools(read % "02" + read % "02" + read % "03"))
    assert len(rows) == 3 and "0x02" in rows[1] and "0x03" in rows[2]


def counter_range(folder):
    """Without etext, the linker's _fini can be much farther along than main or the frame loop."""
    names = {"PASS": "frame", "TICK": "tick"}
    places = {"_start": 0x1000, "main": 0x1100, "frame": 0x1200, "tick": 0x5000, "_fini": 0x6000}
    with patch.object(update_rate_test, "build_counter", return_value=folder / "counter.so"):
        for symbols, end in ((places, 0x6000), (dict(places, etext=0x6100), 0x6100)):
            env = update_rate_test.counting(folder, symbols, names, folder / "counts")
            assert env["HALO2_RATE_TEXT"] == "0x1000 %#x" % (end + update_rate_test.EXTRA_CODE_BYTES)


def observed_calls(folder):
    """update_rate_test.py says whether a function's calls go by the pictures, by the game's updates or by both, and counts the
    functions by their addresses, also when two share a name or when there are too few pictures to say.

    A pictures row gives the game type, updates per picture and picture count.
    A call row gives the address, game type, updates per picture, call count
    and number of pictures with calls."""
    # A C++ function can keep a leading underscore that an ordinary symbol loses.
    assert update_rate_test.plain("?_fini@@YAXXZ") == "_fini"
    assert update_rate_test.plain("_fini") == "fini"
    # Mean calls per picture with 0, 1 and 2 updates. In the first two, 80% and 20% of the calls do not go by the updates:
    # both are still a mixture. In the third there were no pictures without an update, and the calls go by the updates.
    assert update_rate_test.classify([4, 5, 6]) == "both"
    assert update_rate_test.classify([1, 5, 9]) == "both"
    assert update_rate_test.classify([None, 0, 1]) == "update"
    counts = folder / "counts"
    counts.write_text("pictures 1 0 50\npictures 1 1 50\n1 1 1 50 50\n2 1 1 50 50\n")
    output = io.StringIO()
    with patch.object(update_rate_test, "symbols", return_value=({1: "game_loop_tick", 2: "game_loop_tick"}, {})):
        with contextlib.redirect_stdout(output):
            assert update_rate_test.report(None, counts, None)
            counts.write_text("pictures 1 0 1\n3 1 0 1 1\n")
            assert not update_rate_test.report(None, counts, None)
            counts.write_text("")
            assert not update_rate_test.report(None, counts, None)
    totals = [line.split()[0] for line in output.getvalue().splitlines() if "functions called" in line]
    assert totals == ["2", "1", "0"]


def sampled_results(folder):
    """Each subject of x86_in_c_test.cpp starts with fresh counters and a fresh checksum, even when there are no trials.
    The checksums of a few subjects are held against those that x86_in_c_test.py's 32-bit program gives for the same inputs,
    where the replacements agree with the assembly. They change only with a subject or its inputs."""
    nothing_added = "811c9dc5"      # what the program's checksum begins with
    source = x86_in_c_test.source_program()
    with patch.object(x86_in_c_test, "OUT", folder):
        x86_in_c_test.write_blocks(source, x86_in_c_test.source_blocks(source))
    program = folder / "bodies"
    subprocess.run(["clang++", "-std=gnu++11", "-fms-extensions", "-fms-compatibility", "-ffp-contract=off",
                    "-iquote", folder, HERE / "x86_in_c_test.cpp", "-o", program, "-lm", "-pthread"], check=True)
    empty = game_tests.run([program, "0"])
    sums = [line.split()[-1] for line in empty.stdout.splitlines() if line.startswith("  sum ")]
    assert empty.returncode == 1 and sums and set(sums) == {nothing_added}
    one = game_tests.run([program, "1"])
    assert one.returncode == 0 and one.stdout.count("  sum ") == len(sums)
    assert "  sum real_to_long 850d5707" in one.stdout and "  sum real_truncate 050c5707" in one.stdout
    # Nine trials include two with arbitrary float bits and all three matrix product destinations.
    nine = game_tests.run([program, "9"])
    assert nine.returncode == 0
    assert "  sum transform_product b683e98b" in nine.stdout and "  sum orientation_to_matrix f6e9a324" in nine.stdout


def vector_mismatch(folder):
    """Plant a first mismatch with distinct words and check the report and the final conversion slots."""
    source = r"""
#define main run_vectors
#include "vectors_test.c"
#undef main
int main(int argc, char **argv)
{
    calls[0].wrong = 1;
    calls[0].a = (union block){.w = {0, 1, 2, 3}};
    calls[0].b = (union block){.w = {4, 5, 6, 7}};
    calls[0].x = (union block){.w = {8, 9, 10, 11}};
    calls[0].y = (union block){.w = {12, 13, 14, 15}};
    return run_vectors(argc, argv);
}
"""
    program = folder / "vectors"
    subprocess.run(["clang", "-mssse3", "-ffp-contract=off", "-frounding-math", "-iquote", HERE,
                    "-x", "c", "-", "-lm", "-o", program], input=source, text=True, check=True)
    ran = game_tests.run([program, "1", "sums"])
    assert ran.returncode == 1
    lines = ran.stdout.splitlines()
    assert lines[0] == ("vectors: setzero_ps: 1 of 1 differ; first 00000000 00000001 00000002 00000003 and "
                        "00000004 00000005 00000006 00000007: 00000008 00000009 0000000a 0000000b, written out "
                        "0000000c 0000000d 0000000e 0000000f")
    operations = [line.split()[1].partition("-")[2] for line in lines if line.startswith("  sum ")]
    last = ["cvtss_si32", "cvtps_epi32", "cvttps_epi32", "cvtpd_ps", "cvtsd_ss", "mul_pd", "comilt_sd"]
    assert operations[-len(last):] == last


def main():
    build = game_tests.ROOT / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as temp:
        folder = Path(temp)
        decoder_names()
        read_only_calls()
        numeric_formats()
        reciprocal_setting(folder)
        printing_headers()
        heap_wraparound(folder)
        extensionless_header(folder)
        rename_limits()
        constructors_and_variables(folder)
        type_checks()
        counter_range(folder)
        observed_calls(folder)
        sampled_results(folder)
        vector_mismatch(folder)
    print("Compiler layer driver checks passed")


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    main()
