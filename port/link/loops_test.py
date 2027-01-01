#!/usr/bin/env python3
"""port/link/loops_test.py: loops.py on a small object of made-up loops.

    python3 port/link/loops_test.py

The test uses clang to assemble the loops. loops.py uses objdump to read the object.
The test needs none of the game's files.
"""

import contextlib
import io
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import loops  # noqa: E402
from check_results_test import CheckResults  # noqa: E402

# (function, the kind loops.py gives its loop, whether its walk is given up, the code)
MADE = (
    ("reads_a_flag_each_time", "wait", False, "1: cmpl $0, a_flag\n je 1b"),
    ("reads_a_flag_once", "endless", False, "movl a_flag, %eax\n1: testl %eax, %eax\n je 1b"),
    ("stops_on_purpose", "endless", False, "1: jmp 1b"),
    # Each time round the counter is another value, so no state comes twice.
    ("counts_to_a_number_it_is_given", None, True, "movl 4(%esp), %ecx\n1: decl %ecx\n jne 1b"),
    ("counts_with_two_ways_in", None, True,
     "movl 4(%esp), %ecx\n testl %ecx, %ecx\n je 2f\n1: decl %ecx\n2: cmpl 8(%esp), %ecx\n jne 1b"),
    # loops.py leaves these two out.
    ("calls_a_function_each_time", None, False, "1: call another\n cmpl $0, a_flag\n je 1b"),
    ("does_long_work_each_time", None, False, "1:" + " xorl %edx, %eax\n" * loops.MAX_LOOP + " cmpl $0, a_flag\n je 1b"))
LISTED_KINDS = [kind for _, kind, _, _ in MADE if kind is not None]
ABANDONED = sum(given_up for _, _, given_up, _ in MADE)
check = CheckResults()


def made_object(folder):
    source, made = folder / "made.s", folder / "made.o"
    source.write_text("".join(".globl {0}\n{0}:\n{1}\nret\n".format(name, code) for name, _, _, code in MADE))
    subprocess.run(["clang", "--target=i686-linux-gnu", "-c", "-o", str(made), str(source)], check=True)
    return made


def check_each_loop(made):
    rows, gave_up = loops.object_loops(made)
    kinds = {name: kind for kind, name, *_ in rows}
    for name, kind, _, _ in MADE:
        check("%s: %s" % (name.replace("_", " "), kind or "not listed"), kinds.get(name) == kind, rows)
    check("a loop whose walk is given up counts once, however many ways lead into it",
          gave_up == ABANDONED, gave_up)


def check_kept_rows(folder, made):
    kept = folder / "kept.json"
    first, held = loops.scan([made], jobs=1, kept=kept)
    check("nothing is kept before the first look", held == 0, held)
    again, held = loops.scan([made], jobs=1, kept=kept)
    check("the same object is not read again, and has the same rows",
          held == 1 and [list(row) for row in again[0][1]] == [list(row) for row in first[0][1]], held, again)
    kept.write_text("{")
    check("a damaged file of kept rows is not used", loops.scan([made], jobs=1, kept=kept)[1] == 0)


def check_command(made):
    """Check that the loops.py command succeeds and prints the expected number of rows and loop counts."""
    out, said = io.StringIO(), io.StringIO()
    before, sys.argv = sys.argv, ["loops.py", "--jobs", "1", str(made)]
    try:
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(said):
            status = loops.main()
    finally:
        sys.argv = before
    expected = "1 objects: %d waits, %d endless loops; %d loops grow" % (
        LISTED_KINDS.count("wait"), LISTED_KINDS.count("endless"), ABANDONED)
    lines = out.getvalue().splitlines()
    rows = [line.split("\t")[:3] for line in lines[1:]]
    wanted = [[kind, str(made), name] for name, kind, _, _ in MADE if kind is not None]
    check("the command: a line for each loop it lists, and the counts", status == 0 and
          lines[:1] == ["kind\tobject\tfunction\tat\tinstructions\tlisting"] and sorted(rows) == sorted(wanted) and
          said.getvalue().startswith(expected), out.getvalue(), said.getvalue())


def main():
    with tempfile.TemporaryDirectory(prefix="loops-test-") as name:
        folder = Path(name)
        made = made_object(folder)
        check_each_loop(made)
        check_kept_rows(folder, made)
        check_command(made)
    return check.finish()


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
