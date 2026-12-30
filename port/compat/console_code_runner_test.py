#!/usr/bin/env python3
"""Test console_code/test.c, the program that compares the console's functions with the port's.

    python3 port/compat/console_code_runner_test.py

It gets four pairs of functions. One pair agrees, and the others differ on a packed color, however the console's one takes
its arguments. Without time for a single input none counts as compared. A wrong count of inputs and a system call that
fails must make the program end with an error.
Needs clang with a 32-bit host C library."""

import re
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE = Path(__file__).parent / "console_code" / "test.c"
INPUTS = "500"
SECONDS = 30        # time limit for one run, including the test that waits for a one-second alarm
# Supply functions.h directly. Both sides call local functions, so the loader needs just one byte from a file.
# After the name and two addresses, each row gives the argument types, result type,
# calling convention, stack words popped, input register mask, globals and their count.
# Each i denotes an integer and f a float. G means stdcall and A means cdecl.
# In the mask, bit 0 stands for eax.
FUNCTIONS = r"""
#define CONSOLE_BASE 0x10000000u
#define CONSOLE_SIZE 4096u
static struct part const parts[] = {{CONSOLE_BASE, 0, 1, 1}};

/* Return the argument unchanged. With STANDS_STILL set, wait forever without using CPU time,
   as a function waiting for a lock might do. */
static int __attribute__((stdcall, used)) identity(int x)
{
	while (getenv("STANDS_STILL"))
		pause();
	return x;
}

/* Both pixels look like NaNs if the comparison mistakes a packed color for a float. */
static unsigned __attribute__((stdcall, used)) pixel(unsigned red, unsigned green, unsigned blue)
{
	return 0xff800000u | red << 16 | green << 8 | blue | 1;
}

static unsigned __attribute__((stdcall, used)) other_pixel(unsigned red, unsigned green, unsigned blue)
{
	return pixel(red, green, blue) + (red + green + blue == 0);
}

/* Check that the runner finds the float argument in xmm0 even though the table says eax.
   Both functions return their pixel value when the float exceeds -1000 and zero otherwise.
   The wrong register forces the runner to try other ways to pass the arguments.
   A choice that leaves xmm0 unset must fail even if an earlier call left a value there. */
static unsigned __attribute__((stdcall, used)) guarded_pixel(float guard, unsigned red, unsigned green, unsigned blue)
{
	return guard > -1000.0f ? pixel(red, green, blue) : 0;
}

static unsigned __attribute__((naked, used)) other_guarded_pixel(void)
{
	__asm__("comiss 1f, %xmm0\n ja other_pixel\n xor %eax, %eax\n ret $12\n .p2align 2\n 1: .float -1000.0");
}

/* The same color again, by functions that leave their arguments on the stack. Neither looks at the last one, so it makes
   no difference whether the console's function is given it. */
static unsigned __attribute__((cdecl, used)) left_pixel(unsigned red, unsigned green, unsigned blue, unsigned unused)
{
	return pixel(red, green, blue);
}

static unsigned __attribute__((cdecl, used)) other_left_pixel(unsigned red, unsigned green, unsigned blue, unsigned unused)
{
	return other_pixel(red, green, blue);
}

static struct function const functions[] = {
	{"identity", identity, (unsigned)identity, "i", 'i', 'G', 1, 0, NULL, 0},
	{"pixel", pixel, (unsigned)other_pixel, "iii", 'i', 'G', 3, 0, NULL, 0},
	{"guarded", guarded_pixel, (unsigned)other_guarded_pixel, "fiii", 'i', 'G', 3, 1, NULL, 0},
	{"left", left_pixel, (unsigned)other_left_pixel, "iiii", 'i', 'A', 0, 0, NULL, 0}
};

/* (the comparison runs ahead of this, and ends the program) */
int main(void) { return 9; }
"""
# Include these wrappers before test.c so each FAIL_* variable can trigger a specific error.
FAULTS = r"""
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static pid_t start_child(void)
{
	static int children;
	if (children++ && getenv("FAIL_FORK"))
	{
		errno = EAGAIN;
		return -1;
	}
	return fork();
}

/* Exercise the retry after a signal while a worker reports an error. */
static pid_t wait_once_interrupted(int *status)
{
	static int interrupted;
	if (!interrupted++ && getenv("FAIL_TIMER"))
	{
		errno = EINTR;
		return -1;
	}
	return wait(status);
}

#define clock() (getenv("NO_TIME") ? 60 * CLOCKS_PER_SEC : clock())
#define wait wait_once_interrupted
#define fork start_child
#define fflush(stream) (getenv("FAIL_OUTPUT") ? (errno = EIO, EOF) : fflush(stream))
#define sigaltstack(...) (getenv("FAIL_STACK") ? (errno = ENOMEM, -1) : sigaltstack(__VA_ARGS__))
#define setrlimit(...) (getenv("FAIL_LIMIT") ? (errno = EPERM, -1) : setrlimit(__VA_ARGS__))
#define alarm(seconds) alarm(getenv("STANDS_STILL") ? 1 : seconds)
#define setitimer(...) (getenv("FAIL_TIMER") ? (errno = EINVAL, -1) : setitimer(__VA_ARGS__))
"""

# A row of the program's output has the function's name, the changes that its output showed, the differences and the inputs
# tried. -4 stands for "no time" in the place of the differences.
SOME, NO_TIME = r"[1-9]\d*", "-4"


def rows_match(result, differences, tried):
    """Whether the program succeeded and wrote one row for each function, with the differences given by their names."""
    rows = sorted(result.stdout.splitlines())
    return result.returncode == 0 and len(rows) == len(differences) and all(
        re.fullmatch(rf"{name}\t{SOME}\t{differences[name]}\t{tried}", row) for name, row in zip(sorted(differences), rows))


# The functions of the program, and how often each differs
DIFFERENCES = {"identity": "0", "pixel": SOME, "guarded": SOME, "left": SOME}


def compares(result):
    return rows_match(result, DIFFERENCES, INPUTS)


def compares_nothing(result):
    return rows_match(result, dict.fromkeys(DIFFERENCES, NO_TIME), "0")


def leaves_one_out(result):
    """The function that waits for ever has no row, and the others have theirs."""
    return rows_match(result, {name: count for name, count in DIFFERENCES.items() if name != "identity"}, INPUTS)


def refuses(result):
    return result.returncode == 2 and bool(result.stderr)


# The count of inputs that the program is given, the variable that brings about a fault (FAULTS), and what has to come of it.
# The count (1 << 32) + 1 would be a valid 1 if it were cut to 32 bits.
RUNS = ((INPUTS, "", compares), (INPUTS, "NO_TIME", compares_nothing), (INPUTS, "STANDS_STILL", leaves_one_out),
        ("0", "", refuses), (str((1 << 32) + 1), "", refuses), ("-1", "", refuses), (None, "", refuses),
        (INPUTS, "FAIL_FORK", refuses), (INPUTS, "FAIL_STACK", refuses), (INPUTS, "FAIL_LIMIT", refuses),
        (INPUTS, "FAIL_TIMER", refuses), (INPUTS, "FAIL_OUTPUT", refuses))


def build(folder):
    """Build the program with FUNCTIONS and FAULTS in it. Return it and the path of functions.h.
    That file is also the stand-in for the console's program. The test reads one byte of it, so any file will do."""
    header, faults, program = (Path(folder) / name for name in ("functions.h", "faults.h", "runner"))
    header.write_text(FUNCTIONS)
    faults.write_text(FAULTS)
    subprocess.run(["clang", "--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-O1", "-w", "-no-pie",
                    "-include", faults, "-I", folder, SOURCE, "-lm", "-o", program], check=True)
    return program, header


def main():
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        program, console_program = build(folder)
        for count, fault, good_result in RUNS:
            result = subprocess.run([program, console_program] + ([count] if count else []),
                                    env={fault: "1"} if fault else {}, capture_output=True, text=True, timeout=SECONDS)
            good = good_result(result)
            print(f"{fault or count or 'missing count'}: {'ok' if good else 'FAIL'}")
            if not good:
                print(result.stdout + result.stderr, end="")
            failed += not good
    return int(bool(failed))


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    raise SystemExit(main())
