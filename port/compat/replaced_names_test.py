#!/usr/bin/env python3
"""port/compat/replaced_names_test.py: a game function that the port's
library folder has whole must give way to it in a Linux link, where the
game's objects come first.

The block writer (0x2cb510) has a body in the game source that calls two
functions of the console's compression library; the port has no answer for
those, and the game stopped at the first block it packed. msvc.h makes the
game's definition a weak one. The test compiles the game's file as the port
does, looks at the kind of the definition, and links it ahead of a stand-in
for the library folder's function: the stand-in must be the one called.

    python3 port/compat/replaced_names_test.py

Needs clang with a 32-bit host C library; no game data."""

import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WRITER = "?zlib_pack_buffer@@YGJPAEPAJPBEJJP6GPAXPAXJJ@ZP6GX33@Z3@Z"
STAND_IN = r"""
/* the library folder's writer, and the two calls only the game's body makes */
long __attribute__((stdcall)) writer(unsigned char *, long *, unsigned char const *, long, long, void *, void *, void *)
	__asm__("%s");
long __attribute__((stdcall)) writer(unsigned char *d, long *n, unsigned char const *s, long z, long l, void *a, void *r,
	void *o) { return 42; }
long __attribute__((stdcall)) first(void *s, long a, long b, long c, long d, long e, char const *v, long z)
	__asm__("?zlib_deflate_stream_initialize@@YGJPAUs_deflate_stream@@JJJJJPBDJ@Z");
long __attribute__((stdcall)) first(void *s, long a, long b, long c, long d, long e, char const *v, long z) { return -77; }
long __attribute__((stdcall)) second(void *s, long f) __asm__("?zlib_deflate_stream_compress@@YGJPAUs_deflate_stream@@J@Z");
long __attribute__((stdcall)) second(void *s, long f) { return -77; }
int main(void)
{
	long size = 0;
	return writer(0, &size, 0, 0, 0, 0, 0, 0) == 42 ? 0 : 1;
}
""" % WRITER


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(ROOT / "port"))
    os.chdir(ROOT)
    results = load("results", "port/compat/console_results_test.py")
    probe = load("probe", "port/probe.py")
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        game, stand, image = folder + "/game.o", folder + "/stand.o", folder + "/image"
        open(folder + "/stand.c", "w").write(STAND_IN)
        steps = (results.game_command(probe, "src/zlib_deflate_block.cpp", folder) + ["-O2", "-c", "-o", game],
                 ["clang", "--target=i686-linux-gnu", "-w", "-c", folder + "/stand.c", "-o", stand],
                 ["clang", "--target=i686-linux-gnu", "-no-pie", "-Wl,--allow-multiple-definition",
                  "-Wl,--unresolved-symbols=ignore-all", game, stand, "-o", image])
        for step in steps:
            p = subprocess.run(step, capture_output=True, text=True, errors="replace")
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
        print("%s: linked after the game's object, the library folder's writer is the one called" %
              ("ok" if called else "FAIL"))
        failed += not called
    print("replaced names: %d of 2 checks pass" % (2 - failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
