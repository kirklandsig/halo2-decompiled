#!/usr/bin/env python3
"""Test the answer writer, reader and difference categories with a small table in place of the game.
A direct exit leaves no record. The child records SIGSEGV and the parent
records SIGTERM."""

import signal
import struct
import subprocess
import tempfile
from pathlib import Path
from unittest.mock import Mock, patch

import same_answers
from same_answers import Answer, CHANGE, HEADER, KEPT, KINDS, ROOT, Program, kind_of_difference

FIRST_POINTER_OFFSET = 0x400  # Byte offset in trial memory for a pointer in argument word zero.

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


# The first constructor faults. The second must still run, and the trial must see its value.
CONSTRUCTORS = r"""
#include "same_answers.c"

static unsigned initialized;
void bad_start(void) { raise(SIGSEGV); }
void good_start(void) { initialized = 42; }
__asm__(".pushsection game_starts,\"a\"\n.long bad_start, 0, good_start\n.popsection");

static void answer(const uint32_t *in, uint32_t *out)
{
	out[0] = initialized;
	out[1] = *(uint32_t *)(uintptr_t)in[0];
	*(uint32_t *)(uintptr_t)in[0] = ~out[1];
}

const struct row rows[] = {{answer, "p"}};
const int row_count = 1;
"""


def check_program(folder):
    """Check function selection, stand-ins, argument word offsets and the boundary between two records."""
    with patch.object(same_answers, "OUT", folder):
        program = Program("pc", None, Mock())
    program.files = ["x.o"]
    symbols = "x: ?z T\nx: ?a W\nx: ?z T\nx: ?data D\nx: local T\n"
    program.run = lambda command: symbols if "x.o" in command else ""
    program.names(Mock(map=map))
    assert program.functions == ["?a", "?z"]
    assert same_answers.signature(" __cdecl missing(void)") is None
    assert same_answers.signature("public: __thiscall C::C(void)") == ("thiscall", "v", ["p"], "C::C")

    # A defined function that opens files still gets a stand-in.
    program.defined.update({"port_fopen", "?test"})
    program.used = {"port_fopen", "?test", "sqrt", "__aeabi_idiv", "?absent@@YAXXZ"}
    assert program.new_name("?absent@@YAXXZ") == "missing~?absent~~YAXXZ"
    assert program.new_name("port_fopen") == "missing~port_fopen"
    for name in ("?test", "sqrt", "__aeabi_idiv"):
        assert program.new_name(name) == name
    program.calls([], Mock(map=map))
    missing = (program.out / "missing.s").read_text()
    assert [line for line in missing.splitlines() if line.startswith(".globl")] == [
        '.globl "missing~?absent~~YAXXZ"', '.globl "missing~port_fopen"']

    signature = ("fastcall", "f", ["p", "d", "l", "f", "i"], "test")
    declaration, wrapper = program.make_caller(3, {"pc": "?test"}, signature)
    assert "float __fastcall g3(" in declaration
    assert "g3(address(in[0]), real8(in + 1), whole8(in + 3), real4(in[5]), (int)in[6])" in wrapper
    assert "out[0] = v.u;" in wrapper

    changes = b"".join(CHANGE.pack(i, i + 1, i + 2) for i in range(KEPT))
    (program.out / "answers/0").write_bytes(
        HEADER.pack(0, 0, 0, 3, 4, KEPT + 1, 5) + changes + HEADER.pack(0, 1, signal.SIGFPE, 0, 0, 0, 0))
    answers = program.answers()
    first, second = answers[0, 0], answers[0, 1]
    assert first.summary() == (0, (3, 4), KEPT + 1, 5)
    assert first.after[0] == 1 and first.before[KEPT - 1] == KEPT + 1
    assert kind_of_difference(second, first, "i") == "division by zero"


def check_differences():
    """Check the float step limit and how double differences combine with memory changes."""
    def double(value):
        return struct.unpack("<II", struct.pack("<d", value))

    one = 0x3f800000
    pc = Answer(0, double(1.0), 0, 0, {}, {})
    near = pc._replace(result=double(1.0000001))
    assert kind_of_difference(pc, near, "d") == "last places"
    assert kind_of_difference(pc, pc._replace(result=double(2.0)), "d") == "other"
    nan = pc._replace(result=double(float("nan")))
    other = pc._replace(result=double(-float("nan")))
    assert kind_of_difference(nan, other, "d") == "sign of no number"
    assert kind_of_difference(nan, pc, "d") == "other"
    for word, expected in ((one + 16, "last places"), (one + 17, "other"), (0, "other")):
        changed = other._replace(changed=1, after={0: word}, before={0: one})
        assert kind_of_difference(nan, changed, "d") == expected


def check_constructors(start, program, output):
    """Check recovery in the constructor list and one memory change for each trial pattern."""
    done = subprocess.run([*start, program, output, "0", "1", "5"], timeout=20, check=True, capture_output=True)
    assert b"1 starting values" in done.stderr
    data = output.read_bytes()
    for trial in range(5):
        at = trial * (HEADER.size + CHANGE.size)
        row, index, status, result, old, count, _ = HEADER.unpack_from(data, at)
        assert (row, index, status, result, count) == (0, trial, 0, 42, 1)
        assert CHANGE.unpack_from(data, at + HEADER.size) == (FIRST_POINTER_OFFSET, old ^ 0xffffffff, old)


def main():
    _, cc, link, start = KINDS["arm64-32"]
    build = ROOT / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as folder:
        program = Path(folder) / "answers"
        output = Path(folder) / "out"
        check_program(Path(folder))
        check_differences()
        compile_command = ["clang", *cc, *link, "-std=gnu99", "-O1", "-no-pie", "-pthread", "-I",
                           Path(__file__).parent, "-x", "c", "-", "-lm", "-o", program]
        subprocess.run(compile_command, text=True, input=CONSTRUCTORS, check=True)
        check_constructors(start, program, output)
        subprocess.run(compile_command, text=True, input=ROWS, check=True)

        def run(out, first, step, trials):
            return subprocess.run([*start, program, out, str(first), str(step), str(trials)], timeout=20).returncode

        assert run(output, 0, 1, 2) == 0
        # These calls change no trial memory, so each record is just the seven-word header.
        # Check the row, trial, status and first result word.
        rows = [record[:4] for record in HEADER.iter_unpack(output.read_bytes())]
        assert rows == [(0, 0, 0, 42), (0, 1, 0, 42),
                        (2, 0, signal.SIGTERM, 0), (2, 1, signal.SIGTERM, 0),
                        (3, 0, signal.SIGSEGV, 0), (3, 1, signal.SIGSEGV, 0)], rows
        assert run(output, 0, 4, 250) == 0 and output.stat().st_size == 250 * HEADER.size
        for trials in (0, 257):
            assert run(output, 0, 4, trials) == 2
        assert run(output, 0, 0, 1) == 2
        assert run("/dev/full", 0, 4, 1) == 1
        assert run("/dev/full", 0, 4, 250) == 1
        print("PASS completed calls, child exits, signals, trial limits and output errors")


if __name__ == "__main__":
    main()
