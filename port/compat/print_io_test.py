#!/usr/bin/env python3
"""Check the print fixture's line and output limits on a native host.
Use the system formatter so these I/O tests also run without a 32-bit runtime."""

import subprocess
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
    main()
