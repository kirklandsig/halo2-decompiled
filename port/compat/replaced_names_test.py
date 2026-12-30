#!/usr/bin/env python3
"""Check that a stand-in for the port's zlib_pack_buffer wins the Linux link even when
the game's object comes first.

zlib_pack_buffer is called the writer here. The game's writer calls two
unavailable console compression functions. msvc.h marks it weak so the
writer in port/library/encode.c takes precedence.
Link the game's object ahead of a stand-in for the port's writer,
then check the weak symbol with nm and check which function runs.

    python3 port/compat/replaced_names_test.py

Needs clang with a 32-bit host C library; no game data."""

import subprocess
import sys
import tempfile
from pathlib import Path

import game_tests

WRITER = "?zlib_pack_buffer@@YGJPAEPAJPBEJJP6GPAXPAXJJ@ZP6GX33@Z3@Z"
STAND_IN = r"""
/* The replacement returns 42. Both compression stubs return -77.
   The game's writer stops when initialize_stream fails, before it calls compress_stream. */
long __attribute__((stdcall)) writer(unsigned char *, long *, unsigned char const *, long, long, void *, void *, void *)
	__asm__("%s");
long __attribute__((stdcall)) writer(unsigned char *d, long *n, unsigned char const *s,
	long z, long l, void *a, void *r, void *o) { return 42; }
long __attribute__((stdcall)) initialize_stream(void *s, long a, long b, long c, long d, long e, char const *v, long z)
	__asm__("?zlib_deflate_stream_initialize@@YGJPAUs_deflate_stream@@JJJJJPBDJ@Z");
long __attribute__((stdcall)) initialize_stream(void *s, long a, long b, long c, long d, long e, char const *v, long z)
	{ return -77; }

long __attribute__((stdcall)) compress_stream(void *s, long f)
	__asm__("?zlib_deflate_stream_compress@@YGJPAUs_deflate_stream@@J@Z");
long __attribute__((stdcall)) compress_stream(void *s, long f) { return -77; }
int main(void)
{
	long size = 0;
	return writer(0, &size, 0, 0, 0, 0, 0, 0) == 42 ? 0 : 1;
}
""" % WRITER


def main():
    compiler = game_tests.Compiler()
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        game, stand, image = folder + "/game.o", folder + "/stand.o", folder + "/image"
        stand_source = Path(folder, "stand.c")
        stand_source.write_text(STAND_IN)
        writer = game_tests.source_tree.path_of("zlib_deflate_block.cpp")
        steps = (compiler.command(writer, folder) + ["-O2", "-c", "-o", game],
                 ["clang", "--target=i686-linux-gnu", "-w", "-c", stand_source, "-o", stand],
                 ["clang", "--target=i686-linux-gnu", "-no-pie", "-Wl,--allow-multiple-definition",
                  "-Wl,--unresolved-symbols=ignore-all", game, stand, "-o", image])
        for step in steps:
            p = game_tests.run(step)
            if p.returncode:
                print("FAIL: a step of the build: %s" % (p.stdout + p.stderr)[-600:])
                return 1
        kinds = [line.split()[-2] for line in
                 subprocess.run(["nm", game], capture_output=True, text=True).stdout.splitlines()
                 if line.endswith(" " + WRITER)]
        weak = kinds == ["W"]
        print("%s: the game's block writer is a weak definition (nm says %s)" % ("ok" if weak else "FAIL", kinds))
        failed += not weak
        called = subprocess.run([image]).returncode == 0
        print("%s: linked after the game's object, the stand-in for the port's writer is the one called" %
              ("ok" if called else "FAIL"))
        failed += not called
    print("replaced names: %d of 2 checks pass" % (2 - failed))
    return 1 if failed else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
