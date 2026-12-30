#!/usr/bin/env python3
"""Check sorting and formatting without allocation, and how tests handle output, rounding and worker failures.

Run python3 port/compat/failures_test.py on Linux with clang and a 32-bit C library.
The small programs cover cases that the ordinary tests rarely meet.
"""

import subprocess
import sys
import tempfile
from pathlib import Path

import x86_in_c_test

ROOT = Path(__file__).resolve().parents[2]

RUNTIME = r"""
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned short port_wchar;
#define malloc(size) NULL
#include "runtime/print.h"
#include "runtime/sort.h"

static int minimum_first(const void *a, const void *b)
{
	return *(const char *)a - *(const char *)b;
}

static int print(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int count = _vsnprintf(buffer, 32, format, arguments);
	va_end(arguments);
	return count;
}

int main(void)
{
	char text[32];
	/* The middle key is the minimum, so the lower partition is empty. */
	char keys[] = "432101234";
	struct port_sort_part all = {keys, keys + 8}, lower, upper;
	port_sort_divide(all, 1, minimum_first, &lower, &upper);
	if (lower.high < keys || lower.low < keys)
		return 1;
	/* Repeated flags must leave room for the minus implied by a negative width. */
	if (print(text, "%00000000+*d|%--*d|%#.0e", -4, 7, -3, 8, 2.0) != 16 ||
	    strcmp(text, "+7  |8  |2.e+000"))
		return 1;
	return print(text, "value %.1f", 1.25) != 9 || strcmp(text, "value 1.3");
}
"""

NUMBERS = r"""
#include <stdlib.h>
typedef float real;
#define write send_bytes
#include "two_forms/numbers.h"

static unsigned int sent;
/* Accept at most three bytes per call and check where the next write resumes. */
extern "C" int send_bytes(int, const void *data, unsigned int size)
{
	if (getenv("FAIL_WRITE"))
		return -1;
	if (data != (const char *)port_numbers + sent)
		exit(2);
	unsigned int n = size > 3 ? 3 : size;
	sent += n;
	return n;
}
static void port_test()
{
	port_put('a', true, 1, 1);
	port_flush();
	if (sent != sizeof(s_port_number))
		exit(2);
}
"""

EXPECTED_PICTURES_PER_SAMPLE = 200
COUNTER = r"""
#include "update_rate_test_count.c"

int main(void)
{
	static unsigned short ids[3];
	/* The test starts with an empty environment. Missing fields read as zero. */
	if (number("RANGE", 0) || number("RANGE", 1))
		return 1;
	if (setenv("RANGE", "0x10", 1) || number("RANGE", 0) != 16 || number("RANGE", 1))
		return 1;
	if (setenv("RANGE", "0 0x20", 1) || number("RANGE", 0) || number("RANGE", 1) != 32)
		return 1;
	numbers = ids;
	text_size = 3;
	pass = 1;
	tick = 2;
	strcpy(file, "counts");
	strcpy(work, "counts.new");
	/* The first pass starts a picture. Each later pass finishes one. */
	for (int i = 0; i < PICTURES_PER_SAMPLE + 1; i++)
	{
		rate_enter(pass);
		rate_enter(tick);
	}
	return pictures[0][1] != PICTURES_PER_SAMPLE;
}
"""

WORKERS = r"""
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
extern "C" int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *, void *(*)(void *), void *)
{
	*t = 0;
	return getenv("FAIL_CREATE") ? EAGAIN : 0;
}
extern "C" int __wrap_pthread_join(pthread_t, void **)
{
	return EINVAL;
}
#define main compare_blocks
#include "x86_in_c_test.cpp"
#undef main
int main()
{
	every();
	return failed;
}
"""

VECTORS = r"""
#include "vectors_test.c"
int __wrap_fesetround(int mode)
{
	return getenv("FAIL_ROUND") ? 1 : 0;
}
"""


def build(folder, name, source, *flags):
    """SOURCE as a 32-bit program in FOLDER."""
    path = Path(folder, name)
    path.write_text(source)
    program = path.with_suffix("")
    subprocess.run(["clang++" if path.suffix == ".cpp" else "clang", "-m32", "-O2", "-iquote", "port/compat",
                    *flags, path, "-o", program, "-lm"], cwd=ROOT, check=True)
    return program


def runtime_without_allocation(folder):
    """Check that partitioning and formatting work with malloc disabled.
    When the middle key is the minimum, both pointers of the empty lower
    partition must stay at or above the start of the array."""
    subprocess.run([build(folder, "runtime.c", RUNTIME)], check=True)


def numbers_written_in_pieces(folder):
    """Numbers written three bytes at a time arrive whole, and a write that fails is told of."""
    numbers = build(folder, "numbers.cpp", NUMBERS)
    subprocess.run([numbers], env={}, check=True)
    assert subprocess.run([numbers], env={"FAIL_WRITE": "1"}).returncode == 1


def counts_on_a_full_disk(folder):
    """The counts of pictures are written, and a full disk leaves the last whole sample."""
    counter = build(folder, "counter.c", COUNTER)
    subprocess.run([counter], cwd=folder, env={}, check=True)
    counts = Path(folder, "counts")
    assert f"pictures 0 1 {EXPECTED_PICTURES_PER_SAMPLE}" in counts.read_text()
    # A failed write of the next sample must leave the last complete sample intact.
    counts.write_text("previous sample")
    Path(folder, "counts.new").symlink_to("/dev/full")
    subprocess.run([counter], cwd=folder, env={}, check=True)
    assert counts.is_file() and counts.read_text() == "previous sample"


def vector_test_failures(folder):
    """Check that the vector test numbers its checksum slots from 0 in the order it prints them.
    With two inputs it must print the same slot numbers and operation names in the same order as with one.
    It must fail without inputs, when it cannot set the rounding mode and on a full disk."""
    vectors = build(folder, "vectors.c", VECTORS, "-mssse3", "-mfpmath=sse", "-ffp-contract=off", "-frounding-math",
                    "-Wl,--wrap=fesetround")

    def read_slots(count):
        """Read the slot number and operation name from each checksum line."""
        lines = subprocess.check_output([vectors, count, "sums"], text=True).splitlines()
        return [line.split()[1] for line in lines if line.startswith("  sum ")]

    # A second input must reuse all the slots from the first, including the last comparison.
    first = read_slots("1")
    assert first and first == read_slots("2")
    assert [int(slot.split("-")[0]) for slot in first] == list(range(len(first)))
    assert first[-1].endswith("-comilt_sd")
    assert subprocess.run([vectors, "0"]).returncode == 1
    assert subprocess.run([vectors, "1"], env={"FAIL_ROUND": "1"}).returncode == 1
    with open("/dev/full", "wb") as full:
        assert subprocess.run([vectors, "1"], stdout=full).returncode == 1


def worker_creation_and_join_failures(folder):
    """The test of the assembly blocks fails, and says so, when its threads do not start or cannot be waited for."""
    # The thread stubs never start a worker. Trap if a comparison runs anyway.
    for name in x86_in_c_test.BLOCKS:
        for form in ("inc", "call"):
            Path(folder, name + "." + form).write_text("__asm { int 3 }\n")
    workers = build(folder, "workers.cpp", WORKERS, "-std=gnu++11", "-msse2", "-mfpmath=sse", "-fasm-blocks",
                    "-fms-extensions", "-U__OPTIMIZE__", "-iquote", folder, "-pthread",
                    "-Wl,--wrap=pthread_create,--wrap=pthread_join")
    for env in ({"FAIL_CREATE": "1"}, {}):
        done = subprocess.run([workers], env=env, capture_output=True)
        assert done.returncode == 1 and b"float test worker" in done.stderr


def main():
    (ROOT / "build").mkdir(exist_ok=True)
    for test in (runtime_without_allocation, numbers_written_in_pieces, counts_on_a_full_disk, vector_test_failures,
                 worker_creation_and_join_failures):
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            test(folder)
    print("Compiler layer failure tests passed")


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    main()
