#!/usr/bin/env python3
"""port/compat/host_differences_test.py: what this PC's own C library and float unit do otherwise than another PC's
could (port/README.md, "Host differences").

    python3 port/compat/host_differences_test.py [COUNT]

It builds host_differences_test.c for 32-bit Linux with clang and with GCC, where they are there, and prints what each
program measured, with COUNT random numbers for each function (default: 200000). It measures and judges nothing: the
exit status is 0 when the programs ran."""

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
    main()
