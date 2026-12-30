#!/usr/bin/env python3
"""port/online/fault_report_test.py: test the fault report that some whole-game
tests use (system_link_test_host.c) with a small program that faults
(fault_report_test.c).

A fault on any thread must end the program with status 99, name the function it
happened in and its caller, and let out what the program had said before. Where a
stack has run out the callers need not be named: the stack pointer is outside it.
The test takes about a second. Output: build/port/fault-report/. Exit status 0
when it passes."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import build_test  # noqa: E402
from system_link_game_test import symbolize  # noqa: E402

STATUS = 99                             # system_link_test_host.c's fault_report
KINDS = (("main", "a fault on the main thread", ("touch_nothing", "fault_from_here")),
         ("thread", "one on another thread", ("touch_nothing", "fault_from_here")),
         ("main-stack", "the main thread's stack run out", ("run_the_stack_out",)),
         ("thread-stack", "another thread's stack run out", ("run_the_stack_out",)))


def main():
    out = os.path.join(ROOT, "build", "port", "fault-report")
    os.makedirs(out, exist_ok=True)
    program = os.path.join(out, "fault_report_test")
    # not optimized, so that each function has a call of its own
    command = [word for word in build_test.RUNTIME_CC if word != "-O1"] + [
        build_test.NATIVE_FLAG, "-pthread", "-no-pie", os.path.join(HERE, "fault_report_test.c"),
        os.path.join(HERE, "system_link_test_host.c"), "-w", os.path.join(ROOT, build_test.RUNTIME_FAULTS), "-o", program]
    p = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
    if p.returncode:
        print(p.stderr[-3000:])
        return 1
    good = True
    for kind, words, functions in KINDS:
        p = subprocess.run([program, kind], cwd=out, env=build_test.without_settings(os.environ), timeout=60,
                           capture_output=True, text=True)
        named = symbolize(program, p.stderr)
        passes = p.returncode == STATUS and "said before the fault" in p.stdout and all(f in named for f in functions)
        print("  %s: %s (status %d)" % ("ok  " if passes else "FAIL", words, p.returncode))
        if not passes:
            print(p.stderr[:1500])
        good = good and passes
    print("fault report test: %s" % ("pass" if good else "FAIL"))
    return 0 if good else 1


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
