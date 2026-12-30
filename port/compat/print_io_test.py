#!/usr/bin/env python3
"""Check the line and output limits of print_test.c, built as a program of the host.
Use the system formatter so these I/O tests also run without a 32-bit runtime.

An input is "i FORMAT BITS". The answer has the number twice, with a tab between.
The two bad inputs reach print_test.c's TEXT_SIZE (2048) and pass its LINE_SIZE (256).
/dev/full refuses every write. It is open for writing only here, so reading it fails too."""

import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent


def main():
    build = HERE.parents[1] / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as folder:
        program = Path(folder) / "print"
        subprocess.run(["clang", "-O1", "-D_vsnprintf=vsnprintf", HERE / "print_test.c", "-o", program], check=True)
        line = b"i %d 2a"
        good = subprocess.run([program], input=line + b"\r\n" + line, capture_output=True, check=True)
        assert good.stdout == b"42\t42\n" * 2
        with open("/dev/full", "wb") as full:
            assert subprocess.run([program], input=line, stdout=full).returncode == 1
            assert subprocess.run([program], stdin=full).returncode == 1
        for bad in (b"i %2048d 1", line + b"0" * 256):
            result = subprocess.run([program], input=bad, capture_output=True)
            assert result.returncode == 1 and not result.stdout
        print("PASS final line, read and write errors, full text buffer and long input")


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    main()
