"""Check that a program linked with the C files directly under port/runtime
needs at most glibc 2.34 and that its number readers work."""

import concurrent.futures
import re
import subprocess

from folder import library_asked
from stand_ins import OUT, ROOT

# the newest version of the C library the program may ask for, 2.N: Ubuntu
# 22.04 has 2.35, Debian 12 has 2.36
NEWEST_LIBRARY = 34


def link_command(source, program):
    """Return the link command for the 32-bit test program before any runtime objects are added."""
    return ["clang", "--target=i686-linux-gnu", "-no-pie", "-o", str(program), str(source)]


def with_runtime(source, program):
    """Build a 32-bit program from source and the C files directly under
    port/runtime. Link their objects in the same order as port/link.py.
    Compile the objects only if OUT/runtime does not exist. Later calls
    reuse them. linux/test.py clears OUT before the checks begin.
    Return the compiler's or linker's error output, or "" on success."""
    folder = OUT / "runtime"
    files = sorted((ROOT / "port/runtime").glob("*.c"))
    if not folder.exists():
        folder.mkdir(parents=True)
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            for p in pool.map(lambda file: subprocess.run(
                    ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign",
                     "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-msse2", "-mfpmath=sse",
                     "-I" + str(ROOT / "port/platform"), "-c", str(file), "-o", str(folder / (file.stem + ".o"))],
                    capture_output=True, text=True), files):
                if p.returncode:
                    return p.stderr
    objects = [str(folder / (file.stem + ".o")) for file in files]
    p = subprocess.run(link_command(source, program) + objects + ["-lpthread"], capture_output=True, text=True)
    return p.stderr if p.returncode else ""


# Exercise the number readers that glibc 2.38 headers redirect to __isoc23_ names,
# except for wide text and calls with a locale.
OLDER_PROGRAM = """#define _GNU_SOURCE
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
enum input_source { FROM_STRING, FROM_FILE, FROM_STDIN };

static int values(enum input_source source, const char *text, FILE *file, const char *format, ...)
{
	va_list list;
	int read;
	va_start(list, format);
	if (source == FROM_STRING)
		read = vsscanf(text, format, list);
	else if (source == FROM_FILE)
		read = vfscanf(file, format, list);
	else
		read = vscanf(format, list);
	va_end(list);
	return read;
}
int main(void)
{
	char *end;
	int whole = 0, read;
	int from_fscanf = 0, from_vfscanf = 0, from_scanf = 0, from_vscanf = 0, from_vsscanf = 0;
	char word[8] = "";
	float part = 0;
	FILE *file = tmpfile();
	printf("%lld %llu %lld %llu ", strtoll("-9000000000", NULL, 10), strtoull("0xffffffffff", NULL, 16),
		(long long)strtoimax("-7000000000", NULL, 0), (unsigned long long)strtoumax("7000000000", NULL, 10));
	fputs("21 22", file);
	rewind(file);
	read = fscanf(file, "%d", &from_fscanf);
	read += values(FROM_FILE, NULL, file, "%d", &from_vfscanf);
	read += scanf("%d", &from_scanf);
	read += values(FROM_STDIN, NULL, NULL, "%d", &from_vscanf);
	read += values(FROM_STRING, "25", NULL, "%d", &from_vsscanf);
	printf("%d %d %d %d %d %d ", read, from_fscanf, from_vfscanf, from_scanf, from_vscanf, from_vsscanf);
	printf("%ld %lu %ld", strtol(" -0x1f,", &end, 0), strtoul("4294967295", NULL, 10), strtol("077", NULL, 0));
	printf(" %c", *end);
	errno = 0;
	printf(" %d", strtol("99999999999", NULL, 10) == LONG_MAX && errno == ERANGE);
	read = sscanf("12:abc 1.5", "%d:%7s %f", &whole, word, &part);
	printf(" %d %d %s %.1f\\n", read, whole, word, part);
	return 0;
}
"""


def check_library_version(image):
    """Return a description of the glibc requirement and a pass flag.
    The flag is True only if the program names a glibc version and
    the newest version it names is at most 2.NEWEST_LIBRARY."""
    program = "a program linked with the C files directly under port/runtime"
    version = library_asked(image, default=None)
    if version is None:
        return program + " has no C library version", False
    return ("%s asks for glibc 2.%d, 2.%d at most" % (program, version, NEWEST_LIBRARY), version <= NEWEST_LIBRARY)


def older_linux_checks():
    """Check the glibc version required by a program linked with the C files directly under port/runtime.
    Check that its dynamic symbol table has no __isoc23_ names and that
    its number and text readers work with the installed headers.
    Return pairs of a check description and True if the check passes.
    If the build fails, return just the failed build check."""
    folder = OUT / "older"
    folder.mkdir(parents=True)
    source, program, plain = folder / "older.c", folder / "older", folder / "plain"
    source.write_text(OLDER_PROGRAM)
    build_error = with_runtime(source, program)
    if build_error:
        return [("a program with the port's runtime is built: %s" % build_error[-300:], False)]
    checks = [check_library_version(program.read_bytes())]
    p = subprocess.run(["nm", "-D", str(program)], capture_output=True, text=True)
    isoc23_symbols = re.findall(r"__isoc23_\w+", p.stdout)
    checks.append(("and offers the libraries it loads none of its own names for them %s" % (p.stderr or isoc23_symbols),
                   not isoc23_symbols and not p.returncode))

    p = subprocess.run([str(program)], env={"HALO2_PORT_LOG": "0", "HALO2_PORT_ROOT": str(folder / "root")},
                       capture_output=True, text=True, input="23 24\n")
    checks.append(("and it reads numbers and texts as ever (status %d, %r)" % (p.returncode, p.stdout),
                   p.returncode == 0 and p.stdout ==
                   "-9000000000 1099511627775 -7000000000 7000000000 5 21 22 23 24 25 -31 4294967295 63 , 1 3 12 abc 1.5\n"))

    # For comparison, build the same source without the runtime.
    p = subprocess.run(link_command(source, plain), capture_output=True, text=True)
    if p.returncode == 0:
        print("note: without the runtime's own names for them it asks for 2.%d on this system" % library_asked(plain.read_bytes()))
    return checks
