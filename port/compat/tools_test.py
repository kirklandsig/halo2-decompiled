#!/usr/bin/env python3
"""Check the compiler layer's source scans and test drivers without running a 32-bit program.

Start at SourceTests for the source scans and at DriverTests for the test drivers.

    python3 port/compat/tools_test.py

The host tests need clang and the native C and C++ libraries. The stack fill check also uses objdump.
"""

import contextlib
import hashlib
import io
import locale
import os
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

import assembly_carry_test as assembly
import console_code_test as console_code
import console_results_test
import evaluation_order_test as evaluation
import float_order
import float_unit
import float_unit_test as floats
import game_tests
import host_differences_test
import kept_objects
import limits
import msvc_runtime_test as runtime
import narrow_parameters
import replaced_names_test
import same_code
import two_forms_test as two_forms
import type_reports
import x86_in_c_test
from registers import BITS  # console_code_test.py puts console_code/ on the path


class SourceTests(unittest.TestCase):
    def test_register_effects(self):
        for line, reads, writes in (
                ("rdtsc", set(), {"eax", "edx"}), ("cdq", {"eax"}, {"edx"}), ("push eax", set(), set()),
                ("sub ax, ax", set(), {"eax"}), ("mov ax, bx", {"ebx"}, {"eax"}),
                ("add ax, bx", {"eax", "ebx"}, {"eax"}), ("mov [eax], bx", {"eax", "ebx"}, set())):
            self.assertEqual(assembly.effect(line), (reads, writes), line)

    def test_registers_before_a_block(self):
        listing = """example:
mov esi, esp
#APP
mov eax, 1
#NO_APP
mov ecx, 2
#APP
add eax, ecx
mov ebx, esi
#NO_APP"""
        # None means that the value survives. The search skips esi because the compiler sets it to esp.
        self.assertEqual(assembly.judge(listing), [
            ("example", "eax", None), ("example", "ecx", "the compiler writes it in between: mov ecx, 2")])

    def test_effect_pairs(self):
        empty, read, write, call = (evaluation.Effects() for _ in range(4))
        read.reads.add((None, "x"))
        write.writes.add((None, "x"))
        call.calls.add(("f", ()))
        reader = evaluation.Reader({}, set(), "test")
        reader.note(SimpleNamespace(file="test.cpp", line=1), "+", [empty, read, write, call, read])
        self.assertEqual([(left, right) for *_, left, right in reader.pairs],
                         [(read, write), (read, call), (write, call), (write, read), (call, read)])

    def test_call_effects(self):
        # The two functions call one another. A write through their argument
        # reaches a caller's local but must not escape to its own callers.
        argument, local = ("given", 0), ("local", "v")
        forward = ((0, argument),)
        call = ("first", ((0, local),))
        program = evaluation.Program({
            "first": (set(), set(), {("second", forward)}),
            "second": (set(), {(argument, "field x")}, {("first", forward)}),
            "caller": (set(), set(), {call}),
        }, {}, set())
        write = (set(), set(), {call})
        read = ({(local, "")}, set(), set())
        self.assertEqual(program.shared(write, read), {(local, "")})
        self.assertEqual(program.shared((set(), set(), {("caller", ())}), read), set())
        self.assertEqual(program.shared(({(None, "y")}, set(), set()), (set(), {(None, "x")}, set())), set())

    def test_recursion_takes_on_other_calls(self):
        # The function calls itself with its two arguments exchanged, and then another one that writes through the first.
        # The write reaches both arguments only if the call to itself is looked at again.
        first, second = ("given", 0), ("given", 1)
        program = evaluation.Program({
            "exchange": (set(), set(), [("exchange", ((0, second), (1, first))), ("write", ((0, first),))]),
            "write": (set(), {(first, "field x")}, []),
        }, {}, set())
        write = (set(), set(), {("exchange", ((0, first), (1, second)))})
        read = ({(first, "field x"), (second, "field x")}, set(), set())
        self.assertEqual(program.shared(write, read), read[0])

    def test_conflict_description(self):
        # The description names at most four places in sorted order, so z is left out.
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

    def test_cast_warnings_from_failed_compile(self):
        # One unreadable type, one count mismatch, a width match and a change between narrow types.
        warnings = [("f.cpp", str(line), "void (*)(char)", "", target, "") for line, target in enumerate(
            ("unreadable", "void (*)()", "void (*)(bool)", "void (*)(short)"), 1)]
        with patch.object(narrow_parameters, "casts_of", return_value=(False, warnings)):
            rows, failed = narrow_parameters.report_casts(["f.cpp"], 1)
        self.assertEqual(failed, 1)
        self.assertIn("4 (1 to or from a type with another number of parameters, 1 not read)", rows[0])
        self.assertEqual(rows[1:-1], ["  f.cpp:4 parameter 1 char as short"])
        self.assertIn("1 of 1 files do not compile", rows[-1])

    def test_call_groups(self):
        # Two pointer types at one site. A repeated line adds nothing to either group.
        functions = SimpleNamespace(read_names=lambda addresses: None, name=lambda address: "long __cdecl step(long)")
        call = "port runtime: call at f:4 of 0x00000001 through '%s'\n"
        log = call % "void (*)(long)" + (call % "long (*)(char)") * 2
        summary = list(type_reports.report_calls(log, functions, False))
        listed = list(type_reports.report_calls(log, functions, True))
        count = len(summary)
        self.assertEqual(listed[:count], summary)
        self.assertIn("parameter 1 long as char", summary[1])
        self.assertEqual(listed[count], "every place of such a call with each pointer type used there: 2")
        self.assertEqual(listed[count + 1:], ["  f:4 through long (*)(char): long __cdecl step(long)",
                                              "  f:4 through void (*)(long): long __cdecl step(long)"])

    def test_stack_reports(self):
        functions = SimpleNamespace(read_names=lambda addresses: None, around=lambda address: 16, name=lambda start: "step")
        write = ("port runtime: a write past the variables of the function at 0x%08x: "
                 "its stack frame held 0x00000001 in place of 0x00000002\n")
        log = write % 19 + "*** stack smashing detected ***\n" + write % 0
        rows = list(type_reports.report_stack(log, functions))
        self.assertEqual(rows[1:], ["  in step (+0x3)", "  the host library's report, without an address",
                                    "  at 0x00000000, outside the program's named code"])

    def test_llvm_names_and_offsets(self):
        types = float_order.Types('%"two fields" = type { i8, float }')
        address = '[3 x %"two fields"], ptr %p, i32 -1, i32 %index, i32 1'
        self.assertEqual(types.place(address), ("%p", -20, [("%index", 8)]))
        packed = '<{ i8, [2 x double] }>, ptr %p, i32 0, i32 1, i32 1'
        self.assertEqual(types.place(packed), ("%p", 9, []))
        for pointer in ('@"global name"', '%"local name"', '@a.b$1', '%0'):
            load = float_order.LOAD.match('  %"a value" = load float, ptr ' + pointer)
            self.assertEqual(load.groups(), ('%"a value"', pointer))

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

    def test_squares_in_double(self):
        """Under a root the squares are added in double. Of a copy that the source makes, the last two come first."""
        text = """define double @sum(ptr %p) {
  %q = getelementptr float, ptr %p, i32 1
  %r = getelementptr float, ptr %p, i32 2
  %a = load float, ptr %p
  %b = load float, ptr %q
  %c = load float, ptr %r
  %wide.a = fpext float %a to double
  %wide.b = fpext float %b to double
  %wide.c = fpext float %c to double
  %x = fmul contract afn double %wide.a, %wide.a
  %y = fmul contract double %wide.b, %wide.b
  %z = fmul contract double %wide.c, %wide.c
  %pair = fadd contract afn double %x, %y
  %sum = fadd contract afn double %pair, %z
}"""
        self.assertEqual(float_order.after(text), text)
        for name in "abc":
            text = re.sub(r"%%%s\b" % name, "%%own.sroa.%s.copyload" % name, text)
        self.assertEqual(float_order.after(text), text.replace("%x, %y", "%y, %z").replace("%pair, %z", "%pair, %x"))

    def test_listed_sums(self):
        # the same sum twice: the first listed order is for the first one, the second for the other
        text = """define float @"?sum@@YI@Z"(ptr %p) {
  %q = getelementptr float, ptr %p, i32 1
  %r = getelementptr float, ptr %p, i32 2
  %a = load float, ptr %p
  %b = load float, ptr %q
  %c = load float, ptr %r
  %x = fmul contract float %a, %a
  %y = fmul contract float %b, %b
  %z = fmul contract float %c, %c
""" + "".join("""  %%pair%d = fadd contract float %%x, %%y
  %%sum%d = fadd contract float %%z, %%pair%d
""" % (n, n, n) for n in range(2)) + "}"
        x, y, z = (frozenset([offset]) for offset in (0, 4, 8))
        second = "%pair1 = fadd contract float "
        with patch.object(float_order, "LISTED", {"sum": [[x, y, z], [z, y, x]]}):
            self.assertEqual(float_order.after(text), text.replace(second + "%x, %y", second + "%z, %y").replace(
                "%z, %pair1", "%pair1, %x"))

    def test_the_list_of_sums(self):
        """Each function is one of the game's source, and the three products of each sum can be told apart."""
        source = "\n".join(path.read_text(errors="replace") for path in (game_tests.ROOT / "src").rglob("*.cpp"))
        for name, sums in float_order.LISTED.items():
            with self.subTest(function=name):
                self.assertTrue(re.search(r"^\w[^;\n]*\b%s\([^;]*$" % name, source, re.M))
                self.assertEqual({len(set(products)) for products in sums}, {3})

    def test_changed_lists_select_every_file(self):
        """The rounding step reads two lists. same_code.py has to compare all the game's files when one of them changes."""
        lists = {"compat/float_returns.txt", "compat/sum_orders.txt"}
        self.assertLessEqual(lists, set(same_code.how_built(game_tests.ROOT)))


class DriverTests(unittest.TestCase):
    def test_rounding_source_and_cache_key(self):
        # A wrapper supplies the cache key. Its included game file supplies the rounding flags.
        with tempfile.TemporaryDirectory() as folder:
            wrapper = Path(folder, "wrapper.cpp")
            other = Path(folder, "other.cpp")
            game = Path(folder, "src/game.cpp")
            game.parent.mkdir()
            game.touch()
            other.touch()
            wrapper.write_text('#include "src/game.cpp"\n')
            command = ["clang++", str(other), str(wrapper), str(Path(folder, "missing.cpp"))]
            with patch.object(float_unit, "of_the_game", lambda path: path == str(game)):
                self.assertEqual(float_unit.game_file(["clang++", str(game)]), str(game))
                self.assertEqual(float_unit.game_file(command), str(game))
                self.assertIsNone(float_unit.game_file(command[-1:]))
            # Even if an option happens to name a file, it cannot supply the game's flags.
            with patch.object(os.path, "isfile", return_value=True):
                self.assertIsNone(float_unit.game_file(["-DNAME=other.cpp"]))
            with patch.dict(os.environ, HALO2_PORT_KEPT_OBJECTS=folder), \
                    patch.object(kept_objects, "KeptObject") as kept:
                self.assertEqual(float_unit.compile_or_find(command, False), 0)
                self.assertEqual(kept.call_args.args[2], str(wrapper))

    def test_light_projection_mode_report(self):
        # Existing commands select the test by its file name.
        stem = "light_kind_without_a_case"
        result = subprocess.CompletedProcess([], 0, "", "")
        with patch.object(sys, "argv", ["console_results_test.py", stem]), \
                patch.object(game_tests, "build_and_run", return_value=result) as run, \
                contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(console_results_test.main(), 0)
        self.assertEqual(run.call_count, 2)
        for level in ("-O0", "-O2"):
            self.assertIn("light projection mode without a case, " + level, output.getvalue())

    def test_playlist_name_lifetime(self):
        compiler = Mock()
        compiler.command.return_value = ["clang++"]
        get = "matchmaking_hopper_get_name"
        copy = "call x86_thiscallcc void %"
        end = "@llvm.lifetime.end.p0(i64 32,"
        row = "define void @bind_item_row@c_playlist_saved_game_file_list {\n%s\n}"
        with patch.object(game_tests, "run") as run:
            for steps, expected in (([], False), ([copy, get, copy, end], True),
                                    ([copy, get, end], False), ([get, copy, end, copy], False)):
                run.return_value.stdout = row % "\n".join(steps) if steps else ""
                self.assertEqual(console_results_test.playlist_name_lives(compiler, "."), expected)

    def test_cache_names(self):
        # Empty parts still contribute a separator. A non-UTF-8 file name must round trip.
        data = b"a\0\0\xff"
        expected = hashlib.sha256(data).hexdigest()[:40]
        self.assertEqual(kept_objects.digest("a", "", "\udcff"), expected)
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder, "sample")
            file.write_bytes(data)
            self.assertEqual(kept_objects.file_digest(file), expected)

    def test_directives(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder, "test.cpp")
            source.write_text("// @with a.c  b.cpp\n// @flags -DTEST\t-O2\n// @with c.c\nint x;\n// @with ignored.c\n")
            self.assertEqual(game_tests.sources_for(source), [str(source), "a.c", "b.cpp", "c.c"])
            self.assertEqual(game_tests.directive_words(source, "flags"), ["-DTEST", "-O2"])
            self.assertEqual(game_tests.directive_words(source, "only"), [])

    def test_command_output(self):
        command = [sys.executable, "-c", "import sys; sys.stdout.buffer.write(b'\\xff')"]
        self.assertEqual(game_tests.run(command, text=False).stdout, b"\xff")
        self.assertEqual(game_tests.run(command).stdout, b"\xff".decode(locale.getpreferredencoding(False), "replace"))

    def test_replacement_build_failure(self):
        compiler = SimpleNamespace(command=lambda source, folder: ["clang", source])
        # The report keeps the last 600 characters of the output: 595 times x and the word error.
        steps = [subprocess.CompletedProcess([], 0), subprocess.CompletedProcess([], 1, "x" * 600, "error")]
        with patch.object(game_tests, "Compiler", return_value=compiler), patch.object(subprocess, "run", side_effect=steps), \
                contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(replaced_names_test.main(), 1)
        self.assertEqual(output.getvalue(), "FAIL: a step of the build: " + "x" * 595 + "error\n")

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
        # A console record holds the calls, the variables, the count of floating-point operations and
        # the stack words popped. The default search needs at least two of those operations.
        # The row uses "i" for int, "A" for the port's cdecl and 0x2 for the console's argument in ecx.
        name = "?twice@@YAHH@Z"
        console = SimpleNamespace(starts=[1], name={1: name}, facts={1: (set(), {}, 1, 1)},
                                  registers=SimpleNamespace(taken_by=lambda start: BITS["ecx"]),
                                  works_on=lambda start: {}, parts=[], base=0, size=0)
        self.assertEqual(console_code.choose(console, {name: (2, 4)}, False, []), [])
        console.facts[1] = (set(), {}, 2, 1)
        chosen = console_code.choose(console, {name: (2, 4)}, False, [])
        self.assertIn('{"twice", (void *)0x2, 0x1, "i", \'i\', \'A\', 1, 0x2, NULL, 0}', console_code.table(console, chosen))

    def test_implicit_pointers(self):
        self.assertEqual(console_code.Signature("?get@Thing@@QAEHXZ").arguments, "P")
        self.assertEqual(console_code.Signature("?make@Thing@@QAE?AU*@@H@Z").arguments, "PPi")
        self.assertEqual(console_code.Signature("?set@Thing@@SAXH@Z").arguments, "i")

    def test_console_result_helpers(self):
        source = Path(__file__).with_name("console_results_helpers_test.cpp")
        folders = [word for folder in game_tests.source_tree.include_folders()
                   for word in ("-iquote", game_tests.ROOT / folder)]
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder, "helpers")
            subprocess.run(["clang++", "-std=c++11", "-fms-extensions", *folders, source, "-o", program], check=True)
            subprocess.run([program], check=True)

    def test_stack_fill_is_a_call(self):
        # An inlined fill leaves the pattern in the caller's frame, out of reach of the next call.
        compiler = game_tests.Compiler()
        with tempfile.TemporaryDirectory() as folder:
            obj = Path(folder, "fog.o")
            command = compiler.command("port/compat/console_results/menu_model_fog.cpp", folder)
            subprocess.run(command + compiler.levels["-O2"] + ["-c", "-o", obj], check=True)
            code = subprocess.check_output(["objdump", "-dr", obj], text=True)
            self.assertRegex(code, r"\bcall\b.*\n.*port_fill_stack")

    @staticmethod
    def two_part_stream(first, second):
        """Return the records for parts a and b. Each holds the letter, 1 for a known console result,
        the console result and the result of this build."""
        return struct.pack("8I", ord("a"), 1, *first, ord("b"), 1, *second)

    def run_two_forms(self, run, parts, status):
        """Run a two-part test at both levels and return the report and number of decoded streams."""
        compiler = SimpleNamespace(levels={"-O0": ["-O0"], "-O2": ["-O2"]})
        with patch.multiple(game_tests, Compiler=lambda: compiler, tests_in=lambda folder: [Path("f.cpp")],
                            words_of=lambda test, mark: parts, build_and_run=run), \
                patch.object(two_forms, "numbers", wraps=two_forms.numbers) as decode, \
                contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(two_forms.main(), status)
        return output.getvalue(), decode.call_count

    def test_two_forms_decodes_each_run_once(self):
        # Both parts share one output stream per build. Only the second part depends on GAME_BUILD.
        def run(compiler, sources, flags, stem, text):
            on = int(flags[-1].split("=")[1])
            return subprocess.CompletedProcess([], 0, self.two_part_stream((4, 4), (1, on)))

        output, decoded = self.run_two_forms(run, ["a agree: first", "b differ: second"], 0)
        self.assertEqual(decoded, 4)
        self.assertIn("two forms: 4 of 4 pass", output)

    def test_two_forms_failure_order(self):
        # Both builds fail at the second level. Report the first failure under each part.
        error = Mock()
        error.decode.return_value = "first failure"

        def run(compiler, sources, flags, stem, text):
            if "-O2" in flags:
                return subprocess.CompletedProcess([], 2, b"", error if flags[-1].endswith("1") else b"second failure")
            return subprocess.CompletedProcess([], 0, self.two_part_stream((4, 4), (5, 5)))

        output, decoded = self.run_two_forms(run, ["a agree: first", "b agree: second"], 1)
        self.assertEqual(decoded, 2)
        error.decode.assert_called_once_with(errors="replace")
        self.assertEqual([line.split(":")[0] for line in output.splitlines()], [
            "ok   first, -O0", "FAIL first, -O2", "first failure",
            "ok   second, -O0", "FAIL second, -O2", "first failure", "two forms"])

    def test_stale_operand_in_call(self):
        source = x86_in_c_test.source_program()
        instructions = ["bsr eax, value", "mov result, eax"]
        block, names = source.numbered(instructions)
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder, "bits.cpp")
            assembly = "__asm { " + " ; ".join(instructions) + " }"
            file.write_text("int highest(int value) { int result; " + assembly + " return result; }\n")
            found = {block: (file, assembly, instructions, names)}
            self.assertEqual(x86_in_c_test.names_do_not_matter(source, found), [])
            # Keep the old input in the replacement even though the parameter was renamed.
            source.CALLS = [("highest_bit", block, "$2 = x86_bsr(value, $2);")]
            self.assertIn("a renamed variable is not in the call", x86_in_c_test.names_do_not_matter(source, found))

    def test_x86_arguments(self):
        # Only optimized PC bodies get the exhaustive run. Vectors always print checksums.
        success = subprocess.CompletedProcess([], 0, "", "")
        for kind, level, processor, every, extra in (
                ("bodies", "2", "pc", True, ["every"]), ("bodies", "2", "pc", False, []),
                ("bodies", "0", "pc", True, []), ("bodies", "2", "arm", True, []),
                ("vectors", "0", "pc", False, ["sums"]), ("vectors", "2", "arm", True, ["sums"])):
            with patch.object(subprocess, "run", return_value=success) as run:
                x86_in_c_test.build_and_run(kind, level, processor, 9, every, [])
            self.assertEqual(run.call_args.args[0][1:], ["9"] + extra)

    def test_arm_columns(self):
        with patch.object(floats, "results_on_arm", lambda folder, kind, sse: (kind, sse)):
            self.assertEqual(floats.on_arm(floats.ROOT), [
                ("arm", 0, ("arm", True)), ("arm", 1, ("arm", False)),
                ("arm64-32", 0, ("arm64-32", True)), ("arm64-32", 1, ("arm64-32", False))])

    def test_arm_rounding_modes(self):
        probe = game_tests.load("probe", floats.ROOT / "port/probe.py")
        rules = game_tests.load("console_floats", floats.HERE / "not_x86/console_floats.py")
        answers = game_tests.load("answers", floats.HERE / "not_x86/same_answers.py")
        modes = []

        def compile_patterns(command, obj, env):
            modes.append(rules.Floats(command).rounding_option)
            return SimpleNamespace(returncode=0)

        probe.arm_object = compile_patterns
        success = SimpleNamespace(returncode=0, stdout="")
        with tempfile.TemporaryDirectory() as folder, patch.object(floats, "run", return_value=success), \
                patch.object(game_tests, "load", lambda name, path: probe if name == "port_probe" else answers):
            floats.on_arm(Path(folder))
        self.assertCountEqual(modes, ["--sse", "--whole"] * 2)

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

    def test_print_columns(self):
        # For integers the Linux program supplies both columns in one run. Windows supplies only the first.
        # For floats both programs supply only the first column.
        host, windows = Mock(), Mock()
        host.print_programs.return_value = [("", "linux")]
        host.start.return_value = (0, "1.0\n7\t7\n", "")
        windows.print_programs.return_value = [("first", "one"), ("second", "two")]
        windows.start.side_effect = [(0, "1.0\n8\n", ""), (0, "1.0\n7\n", "")]
        results = []

        def record(library, shows, wrong, seen):
            results.append((library, bool(wrong)))

        with patch.object(runtime.print_model, "random_doubles", return_value=[("%.1f", 0x3ff0000000000000)]), \
                patch.object(runtime.print_model, "random_integers", return_value=[("%d", 7)]):
            runtime.try_prints(host, host, 1, record)
            host.print_programs.assert_called_once()
            host.start.assert_called_once()
            runtime.try_prints(windows, host, 1, record)
        self.assertEqual(host.start.call_count, 2)
        self.assertEqual(results, [("", False), ("", False), ("first", False), ("first", True),
                                   ("second", False), ("second", False)])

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
