#!/usr/bin/env python3
"""port/compat/reciprocal_test.py: builds and runs reciprocal_test.c, the test
of the table that stands in for the processor's approximate reciprocal root
(port/compat/reciprocal.h, HALO2_PORT_RECIPROCAL=table).

    python3 port/compat/reciprocal_test.py [all]

With "all" every one of the 2^32 arguments is held against the processor's
instruction (a quarter of a minute); without it every 256th. Then the setting
itself: a small program linked with the compiler layer's runtime
(msvc_runtime.c) says whether the runtime turned the table on, with the
setting, without it and with another word in it. Needs clang with a 32-bit
host C library. The exit status is 0 when every check passes."""

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    with tempfile.TemporaryDirectory() as folder:
        program = str(Path(folder) / "reciprocal_test")
        build = ["clang", "--target=i686-linux-gnu", "-O2", "-msse2", "-mfpmath=sse", "-I", str(ROOT / "port/compat"),
                 "-o", program, str(ROOT / "port/compat/reciprocal_test.c"), "-lm"]
        made = subprocess.run(build, capture_output=True, text=True)
        if made.returncode:
            print(made.stdout + made.stderr)
            print("FAIL: the test program was not built")
            return 1
        ran = subprocess.run([program] + sys.argv[1:2], capture_output=True, text=True)
        print(ran.stdout, end="")
        return 1 if ran.returncode or setting(folder) else 0


SETTING = "HALO2_PORT_RECIPROCAL"
ASKS = "extern int port_reciprocal_by_table;\nint main(void) { return port_reciprocal_by_table ? 7 : 3; }\n"


def setting(folder):
    """the runtime reads the setting before main: 0 when it does, as said"""
    source, runtime, program = (str(Path(folder) / name) for name in ("asks.c", "runtime.o", "asks"))
    Path(source).write_text(ASKS)
    host = ["clang", "--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-mstackrealign"]
    for build in (host + ["-std=c99", "-O1", "-c", str(ROOT / "port/compat/msvc_runtime.c"), "-o", runtime],
                  host + ["-no-pie", source, runtime, "-o", program, "-lm"]):
        made = subprocess.run(build, capture_output=True, text=True)
        if made.returncode:
            print(made.stdout + made.stderr)
            print("FAIL: the program that asks the runtime was not built")
            return 1
    clean = {name: value for name, value in os.environ.items() if name != SETTING}
    wrong = 0
    for value, expected in ((None, 3), ("table", 7), ("1", 3), ("", 3)):
        env = dict(clean) if value is None else dict(clean, **{SETTING: value})
        wrong += subprocess.run([program], env=env).returncode != expected
    print("%s: the runtime turns the table on with %s=table only" % ("FAIL" if wrong else "ok", SETTING))
    return wrong


if __name__ == "__main__":
    sys.exit(main())
