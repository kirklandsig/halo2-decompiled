#!/usr/bin/env python3
"""Check the compiler layer's test drivers without running a 32-bit program.

Run python3 port/compat/compat_tools_test.py with clang on a 64-bit Linux host with 32-bit link libraries.
The C++ test runs the portable replacements alone. x86_in_c_test.py compares them with assembly.
"""

import contextlib
import io
import os
import subprocess
import tempfile
from pathlib import Path
from unittest.mock import patch

import game_tests
import reciprocal_test
import same_code
import start_order_test
import type_reports
import update_rate_test
import x86_in_c_test

HERE = Path(__file__).resolve().parent


def reciprocal_setting(folder):
    """Check that the test removes the inherited reciprocal table setting.
    Both comparisons need a clean environment. Check that the runtime uses
    the table only when the setting explicitly says "table"."""
    test = reciprocal_test
    source = test.ASKS + """
#include <stdlib.h>
#include <string.h>
#include "runtime/reciprocal_blocks.h"
"""
    asks = folder / "asks"
    subprocess.run(["clang", "-iquote", HERE, "-x", "c", "-", "-o", asks], input=source, text=True, check=True)
    with patch.dict(os.environ, {test.SETTING: "table", "KEEP": "yes"}):
        clean = test.without_setting()
        assert test.SETTING not in clean and clean["KEEP"] == "yes"
        assert test.setting_read([asks])
        assert os.environ[test.SETTING] == "table"


def printing_headers():
    """Either header alone and both include orders must declare the same wide printing function."""
    for headers in ("stdio", "wchar", "stdio wchar", "wchar stdio"):
        source = "".join("#include <%s.h>\n" % name for name in headers.split())
        source += "int (__cdecl *print_wide)(wchar_t *, size_t, const wchar_t *, va_list) = _vsnwprintf;\n"
        subprocess.run(["clang++", "-m32", "-fshort-wchar", "-fms-extensions", "-I", HERE, "-x", "c++",
                        "-fsyntax-only", "-"], input=source, text=True, check=True)


def heap_wraparound(folder):
    """Delete across the table boundary, skipping an entry already in its home slot."""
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


def object_names(folder):
    """Check the last allowed rename step and prefix length, and read the constructors of a linked ELF32 file."""
    rows = [("identifier", a, b) for a, b in zip("abcde", "bcdef")]
    names = same_code.Names(rows, [])
    assert names.word("a") == "e"
    assert names.decorated("X" * 11 + "a") == "X" * 11 + "e"
    assert names.decorated("X" * 12 + "a") == "X" * 12 + "a"
    program = start_order_test.build_small(folder)
    image = start_order_test.Program(program, same_code.CONSTRUCTOR_PREFIX)
    assert len(image.slots) == 2
    first = next(address for address, name in image.variables if name == "first")
    assert image.differ([(first, b"a")], [(first, b"b")]) == {"first"}


def type_checks():
    """An unreadable pointer and a discarded return value give different comparison results."""
    function = "long __cdecl step(long)"
    assert type_reports.call_differences(function, "unreadable") is None
    assert type_reports.call_differences(function, "void (*)(long)") == []
    assert type_reports.call_differences(function, "long (*)(char)") == ["parameter 1 long as char"]
    read = "port runtime: bool read at f:4 holds 0x%s: true on the console\n"
    rows = list(type_reports.report_bools(read % "02" + read % "02" + read % "03"))
    assert len(rows) == 3 and "0x02" in rows[1] and "0x03" in rows[2]


def observed_calls(folder):
    """Check that the report counts addresses even when two functions share a name or too few pictures allow classification.

    A pictures row gives the game type, updates per picture and picture count.
    A call row gives the address, game type, updates per picture, call count
    and number of pictures with calls."""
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
    """Each subject starts with fresh counters and checksum, even when there are no trials."""
    test = x86_in_c_test
    source = test.source_program()
    with patch.object(test, "OUT", folder):
        test.write_blocks(source, test.source_blocks(source))
    program = folder / "bodies"
    subprocess.run(["clang++", "-std=gnu++11", "-fms-extensions", "-fms-compatibility", "-ffp-contract=off",
                    "-iquote", folder, HERE / "x86_in_c_test.cpp", "-o", program, "-lm", "-pthread"], check=True)
    empty = game_tests.run([program, "0"])
    sums = [line.split()[-1] for line in empty.stdout.splitlines() if line.startswith("  sum ")]
    assert empty.returncode == 1 and sums and set(sums) == {"811c9dc5"}
    one = game_tests.run([program, "1"])
    assert one.returncode == 0 and one.stdout.count("  sum ") == len(sums)
    assert "  sum real_to_long 850d5707" in one.stdout and "  sum real_truncate 050c5707" in one.stdout


def main():
    build = game_tests.ROOT / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as temp:
        folder = Path(temp)
        reciprocal_setting(folder)
        printing_headers()
        heap_wraparound(folder)
        object_names(folder)
        type_checks()
        observed_calls(folder)
        sampled_results(folder)
    print("Compiler layer driver checks passed")


if __name__ == "__main__":
    main()
