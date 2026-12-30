#!/usr/bin/env python3
"""Measure how the host C library orders ties and rounds math results.

    python3 port/compat/host_differences_test.py [COUNT]

Build host_differences_test.c for 32-bit Linux with each available compiler, clang and GCC.
Print the results for COUNT random inputs per math function (default 200000).
Differences are for inspection. The exit status is 0 if all builds and runs succeed."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE = Path(__file__).resolve().parent / "host_differences_test.c"
COMPILERS = {"clang": ["clang", "--target=i686-linux-gnu"], "gcc": ["gcc", "-m32"]}


def main():
    found = [name for name in COMPILERS if shutil.which(name)]
    if not found:
        sys.exit("host_differences_test.py: needs clang or gcc")
    with tempfile.TemporaryDirectory() as folder:
        for name in found:
            program = str(Path(folder, name))
            subprocess.run([*COMPILERS[name], "-std=c99", "-O1", str(SOURCE), "-lm", "-o", program], check=True)
            print("built with %s:" % name, flush=True)
            subprocess.run([program, *sys.argv[1:]], check=True)


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    main()
