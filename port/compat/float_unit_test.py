#!/usr/bin/env python3
"""port/compat/float_unit_test.py: tests float_unit.py, the compiler step that rounds floats where the console does.

    python3 port/compat/float_unit_test.py              # all three parts
    python3 port/compat/float_unit_test.py --arm        # and the patterns on both kinds of ARM, in an emulator
    python3 port/compat/float_unit_test.py --results    # this build's checksums as rows of EXPECTED, also where that has None

1. The patterns, small functions in float_unit_test.cpp, are compiled in the two forms that the step has for game files.
   One is for a file that the console's compiler built with SSE, where both SSE and the float unit (x87) do arithmetic. The
   other is for a file without SSE, where the float unit does all of it. clang itself uses SSE instructions in both.
   A checksum of each pattern's results on 20,000 inputs has to be the one in EXPECTED. None there means that the game has
   no such function in that form, so nothing is compared.
2. The step must leave some objects alone: one without optimization, one of a file that is not the game's, one whose floats
   are to be clang's own, those with run-time checks, and the vector calls.
3. Each name in float_returns.txt has to be a function of the game that returns a float. What the list is for has a test
   with the game's own code, port/compat/console_results/first_shot_delay.cpp.

Start at main, below the checksums and the test program. It calls results to run the patterns, left_alone to compare
machine code and not_of_the_game to check the names in float_returns.txt.

On ARM the same rules run between other steps (not_x86/console_floats.py). The checksums must be the same.

Needs clang for 32-bit Linux and no game data. With --arm it also needs the tools in not_x86/README.md
unless --results is set.
The exit status is 0 when all checks pass. With --results the program prints the checksums and returns 0 without
running the checks."""

import argparse
import concurrent.futures
import contextlib
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import game_tests

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402
HERE = ROOT / "port" / "compat"
# The game's flags, as far as they matter to these files (port/probe.py has them all)
FLAGS = ["--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2", "-std=gnu++11",
         "-fms-extensions", "-fms-compatibility", "-fno-exceptions", "-fno-rtti", "-fwrapv",
         "-fno-strict-aliasing", "-w", "-DGAME_BUILD=1", "-include", "port/compat/msvc.h",
         "-Iport/compat", "-Iport/platform", *("-I" + folder for folder in source_tree.include_folders())]
# {pattern: (the checksum for a file with SSE, that for one without)}
# The first ones come from running the code that the console's compiler makes of the pattern. Those from
# product_through_a_vector_root on were worked out by hand, step by step, after its code for a function of the game with the
# same steps. None stands where the game has no such function, and the pattern is not compared there.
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
    "sine_three_times": ("35010213", "35010213"),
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
    "two_roots_by_one_number": ("de6ea0cd", "6e8c522b"),
    "root_again_behind_branch": ("4e46b85b", "6f2454fe"),
    "angles_as_direction": ("49253c08", "49253c08"),
    "quotient_and_root": ("a147454f", "e8ea009f"),
    "two_quotients_under_roots": ("96fb5b74", "96fb5b74"),
    "sum_by_number_under_root": ("8f855b75", "d72a3bbc"),
    "sum_under_root_and_beside": ("abf30e9c", "0bb0c721"),
    "quotients_by_equal_roots": ("a2f50f44", "a2f50f44"),
    "quotients_by_a_named_root": ("03b4b074", "a2f50f44"),
    "product_by_shared_number": ("0a3aab37", "88604e78"),
    "sum_in_product_by_number": ("a4db57b5", "c1da0d3e"),
    "two_factors_by_number": ("68db9ced", "7d2274b9"),
    "product_for_sine_and_cosine": ("23d5d74f", "23d5d74f"),
    "inverse_for_sine_and_cosine": ("c09ccb96", "c09ccb96"),
    "sum_for_sine_cosine_and_branch": ("043ec27d", "043ec27d"),
    "squares_under_two_roots": ("0f4ea24d", "60e6d02a"),
    "sum_for_a_sine_and_sse": ("4e78d5ef", "44343072"),
    "two_products_for_sine_and_cosine": ("67cc0828", "13a6f094"),
    "field_for_sine_and_cosine": ("eceb0f58", "eceb0f58"),
    "two_fields_turned": ("6d108e1a", "5d0cadb0"),
    "field_beside_sine": ("5471624a", "4568909c"),
    "difference_of_root_in_sse": ("9c6a2a12", "8e1b7928"),
    "sine_in_long_loop": ("a371a44c", "7811efc2"),
    "root_before_and_behind_call": ("5211b8b2", "5211b8b2"),
    "two_results_and_one_again": ("7d702e43", "7d702e43"),
    "sine_and_cosine_around_call": ("c8c0acde", "c8c0acde"),
    "root_used_in_arm_too": ("0a127e7a", "0d12efd0"),
    "root_for_sine_and_cosine_behind_branch": ("799a71f1", "799a71f1"),
    "root_against_limit_and_arms": ("e297b032", "dd09691b"),
    "limit_against_root": ("edbdd02f", "b669bf7b"),
    "sine_and_cosine_in_two_arms": ("3f9ffe4e", "3f9ffe4e"),
    "three_values_in_turn": ("8a2b46fd", "8a2b46fd"),
    "three_values_last_first": ("a4d45cc8", "a4d45cc8"),
    "three_sums_of_three": ("e5993f50", "5f279ba5"),
    "sine_and_cosine_in_arms_again": ("427f5841", "427f5841"),
    "root_stored_behind_sum": ("920e71f4", "437df53e"),
    "root_behind_products": ("ed33f7ea", "0b49c78e"),
    "two_values_for_one_arm": ("c563a8be", "bed77594"),
    "value_two_branches_on": ("201a8f74", "7dd38bfe"),
    "two_values_two_branches_on": ("568dbf99", "a8d47146"),
    "value_behind_two_ifs": ("1146b5b0", "84b8d60a"),
    "value_down_a_ladder": ("0287d492", "7061742c"),
    "limit_down_a_ladder": ("bab57a13", "2af92e3a"),
    "value_and_its_difference": ("3a50b413", "b12d9b72"),
    "sum_under_root_and_in_arm": ("5af73b3a", "5dfa7a14"),
    "sum_and_its_root_in_arm": ("ecc1d611", "86ab1da8"),
    "distance_used_four_times": ("e1ce3175", "5d9e578b"),
    "larger_of_two_distances": ("9eb608b6", "9eb608b6"),
    "root_in_limit_and_arm": ("a8eee6a1", "9e622020"),
    "distance_in_limit_and_arm": ("cdfc0f2f", "481588cf"),
    "root_in_sum_and_arm": ("027c0627", "4ec96818"),
    "sine_behind_call": ("1f2bd6c1", "1f2bd6c1"),
    "cosine_and_sine_behind_call": ("5f677c66", "5f677c66"),
    "own_vector_by_sine": ("dfeb8847", "dfeb8847"),
    "own_vector_by_stored_sine": ("32b24e84", "32b24e84"),
    "own_vector_scaled": ("0c4aa7af", "fa913da9"),
    "two_own_vectors_turned": ("d3fbc016", "ab05e8cd"),
    "sine_by_number_of_arms": ("f063d43a", "9fba9f0f"),
    "tangent_added_in_arm": ("e4b14fd0", "e4b14fd0"),
    "root_and_sine_of_arms": ("36fdff65", "36fdff65"),
    "root_set_in_arm": ("82181c9c", "7d9fca62"),
    "step_in_one_arm": ("0179ff33", "ab26826b"),
    "root_from_shared_numbers": ("2957b7fe", "8e995b68"),
    "length_of_two_differences": ("571da1e0", "c19a0d21"),
    "root_with_a_limit": ("43041a32", "d8fbce81"),
    "two_returns": ("6c22798f", "6c22798f"),
    "sums_in_two_returns": ("1365a07d", "1365a07d"),
    "variable_of_arms_returned": ("7f712582", "1365a07d"),
    "two_shrunk_to_a_limit": ("664884ca", "056d60b6"),
    "shrunk_by_its_size": ("be75c3dc", "5d2399e1"),
    "two_shrunk_in_a_loop": ("7dd1e010", "4bfd5e82"),
    "error_below_or_above": ("cbecb6d7", "6d4b2de3"),
    "error_below_and_above": ("0c95f8ff", "66076a67"),
    "one_for_each_arm": ("1964275c", "7c1a4801"),
    "one_for_both_arms_above": ("924aa07f", "10b4d224"),
    "worked_on_with_another": ("429fd51b", "092ac07f"),
    "set_to_zero_in_an_arm": ("52daf746", "227c8fef"),
    "set_anew_in_two_arms": ("0c7d2a72", "2e49c8c6"),
    "field_summed_in_a_loop": ("dfd8a143", "5db4920f"),
    "two_fields_summed_in_a_loop": ("1bc33e2f", "81bb91fb"),
    "variable_stored_in_a_loop": ("720d2450", "785d8a97"),
    "variable_for_two_roots": ("133ed192", "253d1b8a"),
    "roots_of_an_equation": ("200e0a71", "bb9af66a"),
    "by_a_divisor_written_out": ("1ff5eeb4", "fda5024b"),
    "by_a_divisor_with_a_name": ("4818d96c", "fda5024b"),
    "parameters_by_a_sum": ("e45e295b", "1751aa96"),
    "product_with_its_sign_turned": ("c1202f47", "f9c98618"),
    "products_of_two_vectors": ("36c1d551", "94d258c8"),
    "squares_in_memory": ("e5a5b899", "42643065"),
    "squares_of_two_differences": ("64379f5f", "48beeaaa"),
    "squares_of_three_variables": ("ceafef79", "a0bb46b0"),
    "squares_with_the_middle_first": ("97d1b652", "a0bb46b0"),
    "squares_over_statements": ("bc377f95", "a0bb46b0"),
    "products_the_other_way": ("36c1d551", "94d258c8"),
    "products_over_statements": ("dde33eac", "94d258c8"),
    "vector_turned": ("aec066b0", "77403f90"),
    "vector_against_rows": ("9f99bbb0", "8832d815"),
    "rows_by_numbers_back": ("b5e702eb", "a5c3884f"),
    "products_and_a_distance": ("f220014d", "34ee606d"),
    "two_products_and_a_number": ("14abb7c3", "afdbc459"),
    "products_of_a_difference": ("3bba3136", "d2126183"),
    "fields_brought_to_length_one": ("ce31dfa8", "da4f2121"),
    "fields_brought_to_length_one_if": ("d3725050", "da4f2121"),
    "results_of_two_calls": ("7ce18002", "9cf89531"),
    # (the steps of c_physlib_motion_force_view::interpolate_sweep)
    "product_through_a_vector_root": ("077fa5f3", "caf306f9"),
    "differences_ahead_of_a_branch": ("c955faec", None),
    "quotient_in_double": ("98b1a733", "98b1a733"),
    "difference_against_a_double": ("ed3dca48", "ed3dca48"),
    "doubled_under_a_root": ("57b206f4", "57b206f4"),
    "remainder_and_a_call": ("b5ea8648", None),
    "product_beside_a_root": ("52741865", "52741865"),
    "half_an_edge_under_a_root": ("63f12dfd", None),
    "record_shortened_in_an_arm": ("95a7dacd", None),
    "own_vector_shortened": ("08431eda", None),
    "products_through_a_vector": ("2cb4d435", None),
    "four_products_of_columns": ("0463c41d", None),
    "four_squares_of_a_blend": ("7cb65eb4", None),
    "four_squares_read_again": ("9b4f087e", None),
    "fields_of_a_copied_record": ("5e345e0b", None),
    "vector_shortened_in_an_arm": ("6c871cdc", None),
    "root_with_a_sign": ("f7e38993", "f7e38993"),
    "total_beside_a_vector": ("c31b658c", "c31b658c"),
    "loop_of_differences": ("5c396f91", None),
    "power_behind_a_branch": ("26b71593", None),
    "sine_of_a_stored_field": ("1ad96614", None),
    "whole_part_of_a_product": ("3ed2f402", None),
    "record_made_and_shortened": ("2b1f1e51", None),
    "rate_across_a_distance": ("ce195c85", None),
    "turned_ahead_of_a_branch": ("7e265d2c", None),
    "angles_within_limits": ("f799f926", None),
    "product_beside_a_product": ("ed3dca48", None),
    "turned_to_both_sides": ("030a3fa9", None),
    "turned_in_each_arm": ("c5b23867", None),
    "root_with_a_chosen_sign": ("9aeeb44e", None),
    "parts_of_a_color": ("b40858bb", None),
    "minus_of_a_zero": ("9e8a6a92", "7750ed92"),
    "root_of_a_constant": ("7631e0cb", None),
    "rest_of_a_copied_vector": ("cbfe1d7f", None),
    "rest_of_a_filled_vector": ("6be11396", None),
    "rest_of_a_vector_elsewhere": ("3a76578e", None),
}
# The start of the program that runs the patterns: the functions that they call, the inputs and the checksum (FNV-1a).
# RUN calls one pattern 20,000 times. Its call can use the numbers a to d, the 16 inputs in, and the outputs o, whose last 16
# begin as copies of the inputs. o and the returned value r, zero for a pattern that returns nothing, go into the checksum
# each time. Zeros follow the inputs in the array in case a pattern reads one group past the end.
PROGRAM = r"""
#include <pthread.h>
#include <stdio.h>
#include <string.h>
struct s_fields;
struct v3;
extern "C" double test_callee(float x) __asm__("?callee@@YAMM@Z");
extern "C" double test_callee(float x) { return (double)x * 1.1 + 0.3; }
extern "C" void test_other(void) __asm__("?other_call@@YAXXZ");
extern "C" void test_other(void) {}
static unsigned state;
static float next(void) { state = state * 1664525u + 1013904223u; return (float)((state >> 8) / 16777216.0 * 3.0 + 0.01); }
extern "C" void test_fill(float *p) __asm__("?fill@@YAXPAUv3@@@Z");
extern "C" void test_fill(float *p) { p[0] = next(); p[1] = next(); p[2] = next(); }
extern "C" void test_keep(float const *p, float *o) __asm__("?keep@@YAXPBUv3@@PAM@Z");
extern "C" void test_keep(float const *p, float *o) { o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; }
static unsigned sum;
/* Give each NaN in the output array the negative sign that x86 gives the square root
   of a negative number. The checksum includes the sign bit. */
static void as_on_a_pc(float *o) {
#ifndef __i386__
	for (int i = 0; i < 24; i++) if (o[i] != o[i]) o[i] = -__builtin_nanf("");
#endif
}
static void add(void const *p, unsigned n) { for (unsigned i = 0; i < n; i++) sum = (sum ^ ((unsigned char const *)p)[i]) * 16777619u; }
#define RUN(name, call) { state = 12345; sum = 2166136261u; for (int q = 0; q < 20000; q++) { \
	static float o[24], in[24]; float a = next(), b = next(), c = next(), d = next(); double r = 0; \
	memset(o, 0, sizeof o); for (int i = 0; i < 16; i++) o[8 + i] = in[i] = next(); (void)a; (void)b; (void)c; (void)d; (void)in; \
	call; as_on_a_pc(o); add(o, sizeof o); add(&r, sizeof r); } printf("%s %08x\n", #name, sum); }
"""

# The end of that program. A pattern's pointers have 4 bytes, also in a 64-bit ARM program. So the patterns run on a thread
# whose stack is a variable of the program, which lies low enough. The float unit rounds to 53 bits, as in the game.
MAIN = r"""
static char stack[1 << 20] __attribute__((aligned(4096)));
int main() {
#ifdef __i386__
	unsigned short x87_53_bits_all_masked = 0x27f;
	__asm__("fldcw %0" : : "m"(x87_53_bits_all_masked));
#endif
	pthread_attr_t own;
	pthread_t thread;
	pthread_attr_init(&own);
	pthread_attr_setstack(&own, stack, sizeof stack);
	return pthread_create(&thread, &own, all, 0) || pthread_join(thread, 0);
}
"""


def patterns():
    """Return the patterns of float_unit_test.cpp as (T for one that returns nothing or R for a float, name, [the types of its
    parameters])."""
    def type_of(parameter):
        return re.match(r"(.*?)\w+$", parameter.strip()).group(1).strip()
    text = (HERE / "float_unit_test.cpp").read_text()
    return [(returns, name, [type_of(parameter) for parameter in parameters.split(",")])
            for returns, name, parameters in re.findall(r"^([TR]) (\w+)\(([^)]*)\) \{", text, re.M)]


def pattern_argument(kind, numbers):
    """Return what RUN hands to a parameter of this type: a buffer for a pointer, else the next of the numbers."""
    if kind == "float *":
        return "o"
    if kind == "v3 *":
        return "(v3 *)o"
    if kind == "s_fields *":
        return "(s_fields *)(o + 8)"
    if kind == "float const *":
        return "in"
    if kind == "double":
        return next(numbers) + " * 1.000000123"         # (a double that is no float)
    if kind == "bool":
        return next(numbers) + " > 1.5f"
    return next(numbers)


def program():
    """Return the text of the program that runs the patterns and prints a line with the name and the checksum of each.
    A float comes back on the float unit, so the program reads it as the double it is there."""
    declared, calls = [], []
    for returns, name, types in patterns():
        numbers = iter("abcd")
        values = [pattern_argument(kind, numbers) for kind in types]
        result = "double" if returns == "R" else "void"
        declared.append('extern "C" %s %s(%s) __asm__("%s");' % (result, name, ", ".join(types), name))
        calls.append("\tRUN(%s, %s%s(%s))" % (name, "r = " if returns == "R" else "", name, ", ".join(values)))
    return PROGRAM + "\n".join(declared) + "\nstatic void *all(void *) {\n" + "\n".join(calls) + "\n\treturn 0; }\n" + MAIN


def run(arguments, **options):
    return subprocess.run(list(map(str, arguments)), cwd=ROOT, capture_output=True, text=True, **options)


def results(folder, form):
    """Compile the patterns in one form, --sse for a file with SSE or --whole for one without, and run them.
    Return {pattern: checksum}. A build that fails ends the test."""
    objects = folder / ("patterns%s.o" % form)
    done = run([sys.executable, HERE / "float_unit.py", form, "clang++"] + FLAGS + ["-O2", "-c", "-o", objects,
                                                                                  "port/compat/float_unit_test.cpp"])
    if done.returncode:
        sys.exit("the patterns do not compile:\n" + done.stderr[-2000:])
    source = folder / "run.cpp"
    source.write_text(program())
    made = folder / ("run%s" % form)
    done = run(["clang++", "--target=i686-linux-gnu", "-msse2", "-O1", "-w", "-no-pie", "-pthread", "-o", made, source, objects, "-lm"])
    if done.returncode:
        sys.exit("the test program does not link:\n" + done.stderr[-2000:])
    return dict(line.split() for line in run([made]).stdout.splitlines())


def on_arm(folder):
    """Return [(the kind of ARM, 0 with SSE and 1 without, {pattern: checksum})], made and run side by side."""
    jobs = [(kind, sse) for kind in ("arm", "arm64-32") for sse in (True, False)]
    # float_unit.game_file looks for src/ under the working directory shared by all four builds.
    # Each source's @flags line tells the build whether the console uses SSE for that file.
    with contextlib.chdir(folder), concurrent.futures.ThreadPoolExecutor(len(jobs)) as pool:
        runs = [(kind, sse, pool.submit(results_on_arm, folder, kind, sse)) for kind, sse in jobs]
        return [(kind, 0 if sse else 1, run.result()) for kind, sse, run in runs]


def results_on_arm(folder, kind, sse):
    """Return {pattern: checksum} for one kind of ARM, from objects made as port/probe.py makes the game's. A build that fails
    ends the test. The result is empty if the program fails, so that every pattern that is compared counts as wrong."""
    answers = game_tests.load("same_answers", HERE / "not_x86/same_answers.py")
    probe = game_tests.load("port_probe", HERE / "../probe.py")
    _, flags, link, start = answers.KINDS[kind]
    folder = folder / "src" / ("%s-%d" % (kind, sse))
    folder.mkdir(parents=True)
    source = folder / "patterns.cpp"
    source.write_text("// @flags /O2%s\n#include \"%s\"\n" % (" /arch:SSE" * sse, HERE / "float_unit_test.cpp"))
    objects, made = source.with_suffix(".o"), folder / "run"
    command = [argument for argument in probe.command(probe.settings(target=kind, cc="cdecl", as_written=True), str(source),
                                                       folder) if argument != "-fsyntax-only"]
    done = probe.arm_object(command[:-1] + ["-O2", command[-1]], objects, None)
    if done.returncode:
        sys.exit("the patterns do not compile for %s:\n%s" % (kind, done.stderr[-2000:]))
    (folder / "run.cpp").write_text(program())
    done = run(["clang++", *flags, "-O1", "-w", "-ffp-contract=off", "-no-pie", "-pthread", *link, "-o", made, folder / "run.cpp",
                objects, "-lm"])
    if done.returncode:
        sys.exit("the test program for %s does not link:\n%s" % (kind, done.stderr[-2000:]))
    done = run([*start, made])
    return dict(line.split() for line in done.stdout.splitlines()) if not done.returncode else {}


def left_alone(folder):
    """Compile some files with clang alone and with the step before it, and compare the disassembly.
    Return [(what the file is, whether both are the same)]."""
    plain = folder / "plain.cpp"
    plain.write_text("#include <math.h>\nfloat f(float a, float b) { return (float)sqrt(a) * b / 3.0f; }\n")
    vectors = folder / "vectors.cpp"
    vectors.write_text("#include <xmmintrin.h>\nvoid f(__m128 *a, __m128 *b) {\n"
                       "\t*a = _mm_mul_ss(_mm_add_ss(_mm_add_ss(*a, *b), *b), _mm_sqrt_ss(*b)); }\n")
    def disassembly(target, compiled):
        """The lines of an object's code but for the one that names the file, or no line if the compiler or objdump failed."""
        if compiled.returncode:
            return []
        code = run(["objdump", "-d", "--no-show-raw-insn", target])
        return [] if code.returncode else [line for line in code.stdout.splitlines() if "file format" not in line]

    alike = []
    checks = "# +-fsanitize=%s +-Wno-unused-command-line-argument"      # (as clang takes them from CCC_OVERRIDE_OPTIONS)
    least_lines = 6     # of a disassembly with some code in it
    # what the file is, the file, the step's own option, clang's options, and the checks in clang's environment
    cases = (
        ("a file that is not the game's", plain, [], ["-O2"], None),
        ("a file without optimization", plain, ["--whole"], ["-O0"], None),
        ("a file whose floats are to be clang's own", plain, ["--whole"], ["-O2", "-DPORT_PLAIN_FLOATS"], None),
        ("a file with checks of memory that the environment asks for", plain, ["--whole"], ["-O2"], "address"),
        ("a file with other checks that the environment asks for", plain, ["--whole"], ["-O2"], "null,bounds"),
        ("the vector calls", vectors, ["--whole"], ["-O2"], None),
    )
    for what, source, step, level, sanitizer in cases:
        env = dict(os.environ, CCC_OVERRIDE_OPTIONS=checks % sanitizer) if sanitizer else None
        made = []
        for before in ([], [sys.executable, HERE / "float_unit.py"] + step):
            target = folder / "alone.o"
            done = run(before + ["clang++"] + FLAGS + level + ["-c", "-o", target, source], env=env)
            made.append(disassembly(target, done))
        by_clang, by_the_step = made
        alike.append((what, by_clang == by_the_step and len(by_clang) >= least_lines))      # (one that failed has no lines)
    return alike


def not_of_the_game():
    """Return the names in float_returns.txt that belong to no function of the game's source that returns a float."""
    wanted = {line for line in (HERE / "float_returns.txt").read_text().splitlines() if line and not line.startswith("#")}
    returned = re.compile(r"^[\w ]*\b(?:real|float) (?:__\w+ )?(?:(\w+)::)?(\w+)\(")
    in_class = re.compile(r"^(?:class|struct) (\w+)")
    found = set()
    for path in source_tree.by_name().values():
        inside = None
        for line in (ROOT / path).read_text(errors="replace").splitlines():
            name = in_class.match(line)
            if name or line.startswith("}"):
                inside = name.group(1) if name and not re.search("[;}]", line) else None
            m = returned.match(line.strip())
            if m:
                owner = m.group(1) or inside
                found.add("%s::%s" % (owner, m.group(2)) if owner else m.group(2))
    return sorted(wanted - found)


def judge(what, names, which, got):
    """Print how many patterns have the console's checksums, and which have not. Return the number of those that have not.
    which is 0 for a file with SSE and 1 for one without. A pattern without a row in EXPECTED counts as wrong."""
    wanted = {name: EXPECTED.get(name, ("no row", "no row"))[which] for name in names}
    names = [name for name in names if wanted[name] is not None]
    wrong = [name for name in names if got.get(name) != wanted[name]]
    print("%s, a file %s SSE: %d of %d as the console's compiler has them%s" % (
        what, ("with", "without")[which], len(names) - len(wrong), len(names), ": not " + ", ".join(wrong) if wrong else ""))
    return len(wrong)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--results", action="store_true", help="print the table EXPECTED as this build gives it")
    ap.add_argument("--arm", action="store_true", help="the patterns on both kinds of ARM too, in an emulator")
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
            bad += judge("patterns", names, which, got)
        for kind, which, got in on_arm(folder) if args.arm else ():
            bad += judge("patterns on %s" % kind, names, which, got)
        for what, same in left_alone(folder):
            bad += not same
            print("%s: %s" % (what, "left alone" if same else "CHANGED"))
    gone = not_of_the_game()
    bad += len(gone)
    print("float_returns.txt: %s" % ("not of the game: " + ", ".join(gone) if gone else
                                     "each name returns a float in the game's source"))
    print("float unit: %s" % ("everything passes" if not bad else "%d FAIL" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
