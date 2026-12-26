#!/usr/bin/env python3
"""port/compat/console_code_runner_test.py: the comparison's own program (console_code/test.c) with two small functions.

A bad count of inputs or a system call that fails has to fail the run, also where every function that was compared agrees.
Needs clang with a 32-bit host C library."""

import re
import subprocess
import tempfile
from pathlib import Path

SOURCE = Path(__file__).parent / "console_code" / "test.c"
# in the place of what console_code_test.py writes; the console's program is any file of a byte or more
FUNCTIONS = r"""
#define CONSOLE_BASE 0x10000000u
#define CONSOLE_SIZE 4096u
static struct part const parts[] = {{CONSOLE_BASE, 0, 1, 1}};

static int __attribute__((stdcall, used)) identity(int x) { return x; }
/* Both pixels look like NaNs if the comparison mistakes a packed colour for a float. */
static unsigned __attribute__((stdcall, used)) pixel(unsigned red, unsigned green, unsigned blue)
{
	return 0xff800000u | red << 16 | green << 8 | blue | 1;
}

static unsigned __attribute__((stdcall, used)) other_pixel(unsigned red, unsigned green, unsigned blue)
{
	return pixel(red, green, blue) + (red + green + blue == 0);
}

static struct function const functions[] = {
	{"identity", identity, (unsigned)identity, "i", 'i', 'G', 1, NULL, 0},
	{"pixel", pixel, (unsigned)other_pixel, "iii", 'i', 'G', 3, NULL, 0}
};

/* (the comparison runs ahead of this, and ends the program) */
int main(void) { return 9; }
"""
# ahead of the program's own text: system calls that fail when the environment asks for it
FAULTS = r"""
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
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
        subprocess.run(["clang", "--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-O1", "-w", "-no-pie", "-include", faults,
                        "-I", folder, SOURCE, "-lm", "-o", program], check=True)
        failed = 0
        for count, fault in (("500", ""), ("0", ""), ("4294967297", ""), ("500", "FAIL_FORK"),
                             ("500", "FAIL_STACK"), ("500", "FAIL_LIMIT"), ("500", "FAIL_TIMER"),
                             ("500", "FAIL_OUTPUT"), (None, ""), ("-1", "")):
            command = [program, header] + ([count] if count else [])
            result = subprocess.run(command, env={fault: "1"} if fault else {}, capture_output=True,
                                    text=True, timeout=30)
            if fault or count != "500":
                good = result.returncode == 2 and bool(result.stderr)
            else:
                rows = sorted(result.stdout.splitlines())
                good = (result.returncode == 0 and len(rows) == 2 and
                        re.fullmatch(r"identity\t[1-9]\d*\t0", rows[0]) and
                        re.fullmatch(r"pixel\t[1-9]\d*\t[1-9]\d*", rows[1]))
            print(f"{fault or count or 'missing count'}: {'ok' if good else 'FAIL'}")
            failed += not good
        return int(bool(failed))


if __name__ == "__main__":
    raise SystemExit(main())
