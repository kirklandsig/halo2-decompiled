#!/usr/bin/env python3
"""Exercise the answer writer with a small table in place of the game.
A direct exit leaves no record. The child records SIGSEGV and the parent
records SIGTERM."""

import signal
import struct
import subprocess
import tempfile
from pathlib import Path

from same_answers import KINDS, ROOT

ROWS = """
#include "same_answers.c"

static void answer(const uint32_t *in, uint32_t *out)
{
	out[0] = 42;
}

static void leave(const uint32_t *in, uint32_t *out)
{
	_exit(2);
}

static void stop(const uint32_t *in, uint32_t *out)
{
	raise(SIGTERM);
}

static void fault(const uint32_t *in, uint32_t *out)
{
	raise(SIGSEGV);
}

const struct row rows[] = {{answer, ""}, {leave, ""}, {stop, ""}, {fault, ""}};
const int row_count = sizeof(rows) / sizeof(*rows);
"""


def main():
    _, cc, link, start = KINDS["arm64-32"]
    build = ROOT / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as folder:
        program = Path(folder) / "answers"
        output = Path(folder) / "out"
        subprocess.run(["clang", *cc, *link, "-std=gnu99", "-O1", "-no-pie", "-pthread", "-I", Path(__file__).parent,
                        "-x", "c", "-", "-lm", "-o", program], text=True, input=ROWS, check=True)

        def run(out, first, step, trials):
            return subprocess.run([*start, program, out, str(first), str(step), str(trials)], timeout=20).returncode

        assert run(output, 0, 1, 2) == 0
        # These calls change no trial memory, so each record is just the seven-word header.
        # Check the row, trial, status and first result word.
        rows = [record[:4] for record in struct.iter_unpack("<7I", output.read_bytes())]
        assert rows == [(0, 0, 0, 42), (0, 1, 0, 42),
                        (2, 0, signal.SIGTERM, 0), (2, 1, signal.SIGTERM, 0),
                        (3, 0, signal.SIGSEGV, 0), (3, 1, signal.SIGSEGV, 0)], rows
        assert run(output, 0, 4, 250) == 0 and output.stat().st_size == 250 * 28
        for trials in (0, 257):
            assert run(output, 0, 4, trials) == 2
        assert run(output, 0, 0, 1) == 2
        assert run("/dev/full", 0, 4, 1) == 1
        assert run("/dev/full", 0, 4, 250) == 1
        print("PASS completed calls, child exits, signals, trial limits and output errors")


if __name__ == "__main__":
    main()
