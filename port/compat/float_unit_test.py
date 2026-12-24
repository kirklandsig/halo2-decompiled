#!/usr/bin/env python3
"""port/compat/float_unit_test.py: float_unit.py's tests.

    python3 port/compat/float_unit_test.py              # both parts
    python3 port/compat/float_unit_test.py --results    # the table EXPECTED as this build gives it

1. The patterns of float_unit_test.cpp, compiled as port/link.py compiles a game file, once as a file with SSE and once as
   one without. The results of 20,000 inputs have to be those of the console's compiler's own code, bit for bit: EXPECTED
   has a checksum of them for each pattern.
2. What the program must leave alone: an object without optimisation, a file that is not the game's, and the vector calls.

Needs clang for 32-bit Linux; no game data. The exit status is 0 when everything agrees."""

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = ROOT / "port" / "compat"
FLAGS = ["--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2", "-std=gnu++11",
         "-fms-extensions", "-fms-compatibility", "-fno-exceptions", "-fno-rtti", "-fwrapv",
         "-fno-strict-aliasing", "-w", "-DGAME_BUILD=1", "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", "-Iinclude"]
# pattern: (a file with SSE, one without), as the console's compiler's code gives them
EXPECTED = {
    "root_times": ("8c977ad0", "8c977ad0"),
    "root_and_root": ("5f84b49b", "5f84b49b"),
    "root_in_quotient": ("b90eaff9", "b90eaff9"),
    "root_named": ("34222fb2", "34222fb2"),
    "root_stored_too": ("b619d071", "b619d071"),
    "directions": ("559d88c8", "559d88c8"),
    "double_narrowed": ("a139c5cf", "a139c5cf"),
    "absolute": ("01074a80", "01074a80"),
    "sum_times_root": ("53107182", "53107182"),
    "sine_of_sum": ("b424f920", "b424f920"),
    "root_of_variable": ("7ffa1ddc", "5dc30d8e"),
    "returned_sum": ("9db797b2", "9db797b2"),
    "returned_twice_used": ("6c2245bd", "6c2245bd"),
    "long_sum": ("19eafccc", "19eafccc"),
    "root_three_times": ("35010213", "35010213"),
    "two_in_two_sums": ("7dbe8d1b", "7dbe8d1b"),
    "inverse_root": ("b52c54ca", "b52c54ca"),
    "derived_variable": ("9b4e8f3e", "9b4e8f3e"),
    "rotation_row": ("595bc46f", "595bc46f"),
    "times_sse": ("e038cbe9", "79a75d8d"),
    "sum_with_sse": ("aa7a1488", "006dff3a"),
    "sum_with_sse_once": ("18fd3e86", "18fd3e86"),
    "one_less_cosine": ("2a006d38", "8763a24f"),
    "one_less_cosine_once": ("5e10fa1a", "5e10fa1a"),
    "dot_times_cosine": ("281d3373", "9eb0108a"),
    "unit_vector": ("7d9490d6", "51ede6dd"),
    "kept_behind_branch": ("4a66884c", "aee4466b"),
    "one_of_two": ("7fb2dcef", "648ba177"),
    "limited": ("f79e4f33", "30148765"),
    "sum_in_loop": ("d323d8ee", "90145920"),
    "result_used": ("6824d072", "6824d072"),
    "result_returned": ("d491deeb", "d491deeb"),
    "two_results": ("bf898188", "bf898188"),
    "root_across_call": ("0494b979", "0494b979"),
    "plain_variable": ("1c674130", "9030c7e2"),
    "from_integers": ("0cbe45eb", "ec00a3e8"),
    "to_integer": ("263f5d3b", "263f5d3b"),
    "by_constants": ("c06ee9ac", "c06ee9ac"),
    "by_one_number": ("84d41cf1", "0ff65c01"),
    "one_and_another": ("fcba5623", "a508458f"),
    "by_one_sum": ("661125d3", "1b4e140d"),
    "behind_branch": ("bc3ea460", "c4642ee6"),
    "in_a_formula": ("b7283ede", "8fbad46b"),
    "in_a_loop": ("fc99e11b", "47f350b8"),
    "whole_by_whole": ("550156cc", "550156cc"),
    "beside_a_stored": ("82b24896", "f43ec193"),
    "minus_sum": ("3b3e41a4", "bb139051"),
    "minus_root": ("455041c3", "455041c3"),
    "minus_variable": ("937a9518", "297c3148"),
    "field_and_limit": ("74a7b856", "3f9bbab4"),
    "field_twice": ("f6eb586e", "85297ed8"),
    "field_and_pointer": ("f910a662", "f910a662"),
    "field_next": ("b9a8ef2d", "b9a8ef2d"),
    "across_a_call": ("06739fd6", "5e1dcd9a"),
    "both_arms": ("b56acf57", "b56acf57"),
    "sign_cleared": ("f530bbd5", "4f10db39"),
    "method_between": ("c05b357f", "280738ea"),
}
PROGRAM = r"""
#include <stdio.h>
#include <string.h>
struct s_fields;
extern "C" double test_callee(float x) __asm__("?callee@@YAMM@Z");
extern "C" double test_callee(float x) { return (double)x * 1.1 + 0.3; }
extern "C" void test_other(void) __asm__("?other_call@@YAXXZ");
extern "C" void test_other(void) {}
static unsigned state;
static float next(void) { state = state * 1664525u + 1013904223u; return (float)((state >> 8) / 16777216.0 * 3.0 + 0.01); }
static unsigned sum;
static void add(void const *p, unsigned n) { for (unsigned i = 0; i < n; i++) sum = (sum ^ ((unsigned char const *)p)[i]) * 16777619u; }
#define RUN(name, call) { state = 12345; sum = 2166136261u; for (int q = 0; q < 20000; q++) { \
	float a = next(), b = next(), c = next(), d = next(), o[24], in[16]; double r = 0; \
	memset(o, 0, sizeof o); for (int i = 0; i < 16; i++) o[8 + i] = in[i] = next(); (void)a; (void)b; (void)c; (void)d; (void)in; \
	call; add(o, sizeof o); add(&r, sizeof r); } printf("%s %08x\n", #name, sum); }
"""


def patterns():
    text = (HERE / "float_unit_test.cpp").read_text()
    return [(m.group(1), m.group(2), [re.match(r"(.*?)\w+$", part.strip()).group(1).strip() for part in m.group(3).split(",")])
            for m in re.finditer(r"^([TR]) (\w+)\(([^)]*)\) \{", text, re.M)]


def program(prefix=""):
    """The program that runs the patterns. A float comes back on the float unit, so it is read as the double it is there."""
    declared, calls = [], []
    for kind, name, types in patterns():
        numbers = iter("abcd")
        values = ["o" if t == "float *" else "(s_fields *)(o + 8)" if t == "s_fields *" else "in" if t == "float const *" else
                  next(numbers) + " * 1.000000123" if t == "double" else next(numbers) for t in types]
        declared.append('extern "C" %s %s(%s) __asm__("%s%s");' % ("double" if kind == "R" else "void", name, ", ".join(types),
                                                                  prefix, name))
        calls.append("\tRUN(%s, %s%s(%s))" % (name, "r = " if kind == "R" else "", name, ", ".join(values)))
    return PROGRAM + "\n".join(declared) + '\nint main() { unsigned short word = 0x27f; __asm__("fldcw %0" : : "m"(word));\n' + \
        "\n".join(calls) + "\n\treturn 0; }\n"


def run(words, **options):
    return subprocess.run([str(w) for w in words], cwd=ROOT, capture_output=True, text=True, **options)


def results(folder, form):
    """{pattern: checksum} of the patterns compiled in one form (--sse, --whole)"""
    objects = folder / ("patterns%s.o" % form)
    done = run([sys.executable, HERE / "float_unit.py", form, "clang++"] + FLAGS + ["-O2", "-c", "-o", objects,
                                                                                  "port/compat/float_unit_test.cpp"])
    if done.returncode:
        sys.exit("the patterns do not compile:\n" + done.stderr[-2000:])
    source = folder / "run.cpp"
    source.write_text(program())
    made = folder / ("run%s" % form)
    done = run(["clang++", "--target=i686-linux-gnu", "-msse2", "-O1", "-w", "-no-pie", "-o", made, source, objects, "-lm"])
    if done.returncode:
        sys.exit("the test program does not link:\n" + done.stderr[-2000:])
    return dict(line.split() for line in run([made]).stdout.splitlines())


def left_alone(folder):
    """Commands whose object has to be clang's own, byte for byte. [(what, whether it is)]"""
    plain = folder / "plain.cpp"
    plain.write_text("#include <math.h>\nfloat f(float a, float b) { return (float)sqrt(a) * b / 3.0f; }\n")
    vectors = folder / "vectors.cpp"
    vectors.write_text("#include <xmmintrin.h>\nvoid f(__m128 *a, __m128 *b) {\n"
                       "\t*a = _mm_mul_ss(_mm_add_ss(_mm_add_ss(*a, *b), *b), _mm_sqrt_ss(*b)); }\n")
    out = []
    for what, source, step, level in (("a file that is not the game's", plain, [], "-O2"),
                                      ("a file without optimisation", plain, ["--whole"], "-O0"),
                                      ("the vector calls", vectors, ["--whole"], "-O2")):
        made = []
        for before in ([], [sys.executable, HERE / "float_unit.py"] + step):
            target = folder / "alone.o"
            done = run(before + ["clang++"] + FLAGS + [level, "-c", "-o", target, source])
            text = run(["objdump", "-d", "--no-show-raw-insn", target]).stdout if not done.returncode else done.stderr
            made.append([line for line in text.splitlines() if "file format" not in line])
        out.append((what, made[0] == made[1] and len(made[0]) > 5))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--results", action="store_true", help="print the table EXPECTED as this build gives it")
    args = ap.parse_args()
    bad = 0
    with tempfile.TemporaryDirectory(prefix="float-unit-") as folder:
        folder = Path(folder)
        forms = [results(folder, form) for form in ("--sse", "--whole")]
        if args.results:
            for name in forms[0]:
                print('    "%s": ("%s", "%s"),' % (name, forms[0][name], forms[1][name]))
            return 0
        names = [name for _, name, _ in patterns()]
        for which, got in enumerate(forms):
            wrong = [name for name in names if got.get(name) != EXPECTED.get(name, ("", ""))[which]]
            bad += len(wrong)
            print("patterns, a file %s SSE: %d of %d as the console's compiler has them%s" % (
                ("with", "without")[which], len(names) - len(wrong), len(names), ": not " + ", ".join(wrong) if wrong else ""))
        for what, same in left_alone(folder):
            bad += not same
            print("%s: %s" % (what, "left alone" if same else "CHANGED"))
    print("float unit: %s" % ("everything passes" if not bad else "%d FAIL" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
