#!/usr/bin/env python3
"""Check the compiler layer's source scans and test drivers without running a 32-bit program.

    python3 port/compat/tools_test.py

The host math test needs clang and the native C library.
"""

import contextlib
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

import assembly_carry_test as assembly
import console_code_test as console_code
import evaluation_order_test as evaluation
import float_order
import float_unit_test as floats
import host_differences_test
import limits
import msvc_runtime_test as runtime
import narrow_parameters


class SourceTests(unittest.TestCase):
    def test_register_effects(self):
        for line, reads, writes in (
                ("rdtsc", set(), {"eax", "edx"}), ("cdq", {"eax"}, {"edx"}), ("push eax", set(), set()),
                ("sub ax, ax", set(), {"eax"}), ("mov ax, bx", {"ebx"}, {"eax"}),
                ("add ax, bx", {"eax", "ebx"}, {"eax"}), ("mov [eax], bx", {"eax", "ebx"}, set())):
            self.assertEqual(assembly.effect(line), (reads, writes), line)

    def test_conflict_description(self):
        self.assertEqual(evaluation.shown([]), "")
        places = [(None, "z"), (("given", 0), "field x"), (("local", "s"), ""), (None, "a"), (None, "b")]
        self.assertEqual(evaluation.shown(places), "a, b, the variable s, what it is given, field x")

    def test_nested_parameters(self):
        # Only the outer function's parameters can be read in its body.
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder, "test.cpp")
            source.write_text("void f(void (*call)(int, short local, int), short arg)\n"
                              "{\n    short local = 0;\n    use(*(int *)&local, *(int *)&arg);\n}\n")
            wide, narrow = narrow_parameters.reads_of(source)
            self.assertEqual([row[4] for row in wide], ["arg"])
            self.assertEqual(narrow, [])

    def test_fields_in_descending_order(self):
        lines = ["  %p = load ptr, ptr %base", "  %q = getelementptr float, ptr %p, i32 1",
                 "  %x = load float, ptr %p", "  %y = load float, ptr %q",
                 "  %a = fmul contract float %y, %y", "  %b = fmul contract float %x, %x"]
        body = float_order.Body(lines, float_order.Types(""))
        a, b = (float_order.product(body, name) for name in ("%a", "%b"))
        self.assertTrue(body.behind_one_pointer(a, b))
        self.assertFalse(body.behind_one_pointer(b, a))

    def test_marked_additions(self):
        text = """define float @sum() {
  %x = fmul afn float %a, %a
  %y = fmul float %b, %b
  %z = fmul float %c, %c
  %pair = fadd afn float %y, %x
  %sum = fadd afn float %z, %pair
}"""
        self.assertEqual(float_order.after(text), text.replace("%y, %x", "%y, %z").replace("%z, %pair", "%pair, %x"))


class DriverTests(unittest.TestCase):
    def test_host_math_order(self):
        # The order within each precision determines the random seed for each function.
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder, "host")
            subprocess.run(["clang", "-std=c99", host_differences_test.SOURCE, "-lm", "-o", program], check=True)
            lines = subprocess.check_output([program, "1"], text=True).splitlines()
        functions = [line.split()[1] for line in lines if line.startswith("math: ") and "random arguments" not in line]
        self.assertEqual(functions, "sin cos tan asin acos atan atan2 exp exp2 log log10 pow sinf cosf tanf expf logf powf".split())

    def test_global_names(self):
        renames = io.StringIO("kind\told\tnew\nidentifier\told_name\tnew_name\n")
        globals_csv = io.StringIO('address,name,comment\n0012,score,"one, two"\n')
        with patch("builtins.open", side_effect=[renames, globals_csv]):
            names = console_code.console_names()
        self.assertEqual(names.word("old_name"), "new_name")
        self.assertEqual(names.word("g_12"), "score")

    def test_console_table(self):
        # Check the generated row for an int function with one int argument.
        # Its console address is 1 and its port address is 2.
        # The console record gives two instructions and one stack word popped.
        # The row uses "i" for int and "A" for the calling convention in the name.
        name = "?twice@@YAHH@Z"
        console = SimpleNamespace(starts=[1], name={1: name}, facts={1: (set(), {}, 2, 1)},
                                  works_on=lambda start: {}, parts=[], base=0, size=0)
        chosen = console_code.choose(console, {name: (2, 4)}, False, [])
        self.assertIn('{"twice", (void *)0x2, 0x1, "i", \'i\', \'A\', 1, NULL, 0}', console_code.table(console, chosen))

    def test_pattern_arguments(self):
        types = ["float *", "double", "v3 *", "float", "s_fields *", "float const *", "float"]
        with patch.object(floats, "patterns", return_value=[("R", "mix", types)]):
            self.assertIn("RUN(mix, r = mix(o, a * 1.000000123, (v3 *)o, b, (s_fields *)(o + 8), in, c))",
                          floats.program())

    def test_sanitizers(self):
        settings = []

        def compile_or_disassemble(command, env=None):
            if "clang++" in command:
                settings.append(env and env["CCC_OVERRIDE_OPTIONS"].split()[1])
            return SimpleNamespace(returncode=0, stdout="line\n" * 6)

        with tempfile.TemporaryDirectory() as folder, patch.object(floats, "run", compile_or_disassemble):
            floats.left_alone(Path(folder))
        # Each case compiles once directly and once through float_unit.py.
        self.assertEqual(settings, [None] * 6 + ["+-fsanitize=address"] * 2 + ["+-fsanitize=null,bounds"] * 2 + [None] * 2)

    def test_assume_reports(self):
        output = "__assume(0) places reached: 1"
        report = "port runtime: __assume(0) reached at msvc_runtime_test.cpp:2 (f): goes on with the next\n"
        self.assertFalse(runtime.everything_passes(0, output, report)[0])
        for errors in ("", report * 2, report.replace("msvc_runtime", "other")):
            self.assertTrue(runtime.everything_passes(0, output, errors)[0])

    def test_stop_reports(self):
        stop = "port runtime: __assume(0) reached at f.cpp:1 (f): Stopping"
        refused = ("port runtime: operator delete of 0x00000011, called from 0x00000022: "
                   "operator new did not return this address")
        for check, output, report in ((runtime.stops_at_assume, "", stop), (runtime.refuses_delete, "00000011", refused)):
            self.assertFalse(check(1, output, report)[0])
            self.assertTrue(check(0, output, report)[0])
            self.assertTrue(check(1, output, "")[0])
        self.assertTrue(runtime.refuses_delete(1, "00000012", refused)[0])

    def test_runtime_failure_between_successes(self):
        def run_checks(build, say):
            say("", "one", "", "ok")
            say("", "two", "wrong", "")
            say("", "three", "", "ok")

        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()) as output:
            build = SimpleNamespace(front=[], out=Path(folder), log=[])
            with patch.object(sys, "argv", ["test", "--prints", "0"]), patch.object(runtime, "LinuxBuild", return_value=build), \
                    patch.object(runtime, "try_runs", run_checks):
                self.assertEqual(runtime.main(), 1)
            self.assertEqual(output.getvalue().splitlines(), ["PASS one: ok", "FAIL two: wrong", "PASS three: ok"])

    def test_requested_systems(self):
        with patch.object(limits, "Linux", return_value="linux"), patch.object(limits, "Wine", return_value="wine"), \
                patch.object(limits, "Arm", lambda compiler, folder, kind: kind):
            for wine, arm, expected in ((False, False, ["linux"]), (True, False, ["wine"]),
                                        (False, True, ["arm", "arm64-32"]), (True, True, ["wine", "arm", "arm64-32"])):
                args = SimpleNamespace(wine=wine, arm=arm)
                self.assertEqual(limits.requested_systems(args, None, None), expected)

    def test_limit_status(self):
        # The first test needs the port's checks. The second must pass in both forms.
        def play(sources, level, on, stem):
            success = on or Path(sources[0]).stem == "both"
            return SimpleNamespace(returncode=0 if success else 1, stdout="", stderr="")

        system = SimpleNamespace(name="", forms=[("-O2", 1), ("-O2", 0)], play=play)
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()) as output:
            for name, text in (("checked", ""), ("both", "// @without passes: also safe without the check\n")):
                Path(folder, name + ".cpp").write_text(text + '#include "../src/file.cpp"\n')
            with patch.object(sys, "argv", ["limits"]), patch.object(limits.game_tests, "Compiler"), \
                    patch.object(limits, "Linux", return_value=system):
                self.assertEqual(limits.main(folder, "limits", "test"), 0)
            self.assertIn("limits: 4 of 4 pass", output.getvalue())


if __name__ == "__main__":
    unittest.main()
