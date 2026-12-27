#!/usr/bin/env python3
"""Test the comparison runner in console_code/test.c. One pair of functions agrees and
the others differ on a packed color, however the console's one takes its arguments.
Without time for a single input none counts as compared. Invalid input counts and
simulated system call failures must make the runner report an error.
Needs clang with a 32-bit host C library."""

import re
import subprocess
import tempfile
from pathlib import Path

SOURCE = Path(__file__).parent / "console_code" / "test.c"
# Supply functions.h directly. Both sides call local functions, so the loader needs just one byte from a file.
# After the name and two addresses, each row gives the argument types, result type,
# calling convention, stack words popped, input register mask, globals and their count.
# Each i denotes an integer and f a float. G means stdcall and A means cdecl.
# In the mask, bit 0 stands for eax.
FUNCTIONS = r"""
#define CONSOLE_BASE 0x10000000u
#define CONSOLE_SIZE 4096u
static struct part const parts[] = {{CONSOLE_BASE, 0, 1, 1}};

static int __attribute__((stdcall, used)) identity(int x) { return x; }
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
#define setitimer(...) (getenv("FAIL_TIMER") ? (errno = EINVAL, -1) : setitimer(__VA_ARGS__))
"""


def main():
    with tempfile.TemporaryDirectory() as folder:
        header, faults, program = (Path(folder) / name for name in ("functions.h", "faults.h", "runner"))
        header.write_text(FUNCTIONS)
        faults.write_text(FAULTS)
        subprocess.run(["clang", "--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-O1", "-w", "-no-pie",
                        "-include", faults, "-I", folder, SOURCE, "-lm", "-o", program], check=True)
        failed = 0
        for count, fault in (("500", ""), ("500", "NO_TIME"), ("0", ""), (str((1 << 32) + 1), ""), ("500", "FAIL_FORK"),
                             ("500", "FAIL_STACK"), ("500", "FAIL_LIMIT"), ("500", "FAIL_TIMER"),
                             ("500", "FAIL_OUTPUT"), (None, ""), ("-1", "")):
            command = [program, header] + ([count] if count else [])
            result = subprocess.run(command, env={fault: "1"} if fault else {}, capture_output=True,
                                    text=True, timeout=30)
            if fault == "NO_TIME":
                good = result.returncode == 0 and re.fullmatch(r"(?:\w+\t[1-9]\d*\t-4\t0\n){4}", result.stdout)
            elif fault or count != "500":
                good = result.returncode == 2 and bool(result.stderr)
            else:
                rows = sorted(result.stdout.splitlines())
                counts = ("guarded", "[1-9]\\d*"), ("identity", "0"), ("left", "[1-9]\\d*"), ("pixel", "[1-9]\\d*")
                good = result.returncode == 0 and len(rows) == len(counts) and all(
                    re.fullmatch(rf"{name}\t[1-9]\d*\t{count}\t500", row) for (name, count), row in zip(counts, rows))
            print(f"{fault or count or 'missing count'}: {'ok' if good else 'FAIL'}")
            if not good:
                print(result.stdout + result.stderr, end="")
            failed += not good
        return int(bool(failed))


if __name__ == "__main__":
    raise SystemExit(main())
