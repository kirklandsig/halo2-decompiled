"""Check how the graphics tools build tests, report results and compute the frame checksum.
The build checks cover the order of objects, which warnings count as failures and when a failed build stops.
The result checks cover run_built for a test built like the game and run_host_test for a host C test.
The tests replace the calls that compile and start programs. They need no compiler or graphics driver."""

import contextlib
import io
from pathlib import Path
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import graphics_tools as tools


class GraphicsToolsTest(unittest.TestCase):
    def setUp(self):
        self.log = []
        self.clean = SimpleNamespace(returncode=0, stderr="")
        self.warning = SimpleNamespace(returncode=0, stderr="warning\n")
        self.failed = SimpleNamespace(returncode=1, stderr="error\n")

    def test_command_logs_keep_both_streams_in_order(self):
        exe = tools.OUT / "example"
        result = SimpleNamespace(stdout="out", stderr="err\n", returncode=0)
        with patch.object(tools.subprocess, "run", return_value=result), patch.object(Path, "write_text"), \
                patch.object(tools, "compile_and_link_test", return_value=exe), \
                patch.object(tools, "run_test_program", return_value=(result.stdout, result.stderr, 0)):
            tools.run(["cc", exe], self.log)
            tools.run_built(exe, self.log, words=("levels", 2))
            tools.run_host_test("example.c", [], self.log)
        self.assertEqual(self.log, [f"$ cc {exe}\nouterr\n", f"$ {exe} levels 2\nouterr\n", f"$ {exe}\nouterr\n"])

    def test_compile_diagnostic_keeps_last_3000_characters_after_stripping(self):
        tail = "x" * 2999 + "!"
        self.failed.stderr = "prefix" + tail + "\n "
        with patch.object(tools, "game_cxx", return_value=[]), patch.object(tools, "run", return_value=self.failed), \
                contextlib.redirect_stdout(io.StringIO()) as said:
            self.assertIsNone(tools.build_test("example.c", [], self.log))
        self.assertEqual(said.getvalue(), "example.c: the test did not compile\n" + tail + "\n")

    def test_device_keeps_failure_after_clean_compile(self):
        sources = [tools.GRAPHICS / name for name in ("a.c", "b.c", "c.c")]
        for problem in (self.warning, self.failed):
            with patch.object(Path, "glob", return_value=sources), patch.object(Path, "mkdir"), \
                    patch.object(tools, "run", side_effect=[self.clean, problem, self.clean]), \
                    contextlib.redirect_stdout(io.StringIO()) as said:
                ok, objects = tools.build_device(self.log)
            self.assertFalse(ok)
            self.assertEqual(len(objects), 3)
            self.assertIn("device: b.c:", said.getvalue())

    def test_runtime_and_window_object_order(self):
        runtime = tools.ROOT / "port/runtime"
        sources = [runtime / "shared.c", runtime / "memory.c"]
        with patch.object(Path, "glob", side_effect=[sources, [tools.WINDOW / "shared.c"]]), \
                patch.object(Path, "mkdir"), patch.object(Path, "exists", return_value=False), \
                patch.object(tools.shutil, "which", return_value="llvm-ar"), \
                patch.object(tools, "runtime_cc", return_value=["rt"]), \
                patch.object(tools, "folder_cc", return_value=["win"]), \
                patch.object(tools, "run", return_value=self.warning) as run:
            objects = tools.build_runtime_files(self.log)
            archive = tools.build_window_archive(self.log)
        folder = tools.OUT / "obj"
        self.assertEqual(objects, [str(folder / ("runtime_" + Path(name).stem + ".o")) for name in tools.RUNTIME_FILES])
        self.assertEqual(archive, str(folder / "window_and_runtime.a"))
        commands = [call.args[0] for call in run.call_args_list]
        self.assertEqual(commands[:-3], [["rt", "-c", name, "-o", obj] for name, obj in zip(tools.RUNTIME_FILES, objects)])
        rt, win = (str(folder / (prefix + "_shared.o")) for prefix in ("runtime", "window"))
        self.assertEqual(commands[-3:], [["rt", "-c", "port/runtime/shared.c", "-o", rt],
                                         ["win", "-c", "port/window/shared.c", "-o", win],
                                         ["llvm-ar", "rcs", archive, rt, win]])

    def test_runtime_and_window_stop_at_first_failure(self):
        for build, label, name in ((tools.build_runtime_files, "runtime", tools.RUNTIME_FILES[1]),
                                   (tools.build_window_archive, "window", "port/runtime/b.c")):
            sources = [tools.ROOT / "port/runtime" / name for name in ("a.c", "b.c")]
            with patch.object(Path, "glob", side_effect=[sources, [tools.WINDOW / "c.c"]]), \
                    patch.object(Path, "mkdir"), patch.object(tools.shutil, "which", return_value="ar"), \
                    patch.object(tools, "run", side_effect=[self.clean, self.failed]) as run, \
                    contextlib.redirect_stdout(io.StringIO()) as said:
                self.assertIsNone(build(self.log))
            self.assertEqual(run.call_count, 2)
            self.assertEqual(said.getvalue(), "%s: %s failed\nerror\n" % (label, name))

    def test_game_build_takes_warnings_and_host_build_does_not(self):
        with patch.object(tools, "game_cxx", return_value=["cxx"]), \
                patch.object(tools, "run", side_effect=[self.warning, self.clean, self.warning]) as run, \
                contextlib.redirect_stdout(io.StringIO()) as said:
            self.assertEqual(tools.build_test("game.cpp", [], self.log), tools.OUT / "game")
            self.assertIsNone(tools.run_host_test("host/example.c", [], self.log, "-stops"))
        self.assertEqual(run.call_count, 3)
        run.assert_called_with(tools.RUNTIME_CC + ["-c", "port/graphics/host/example.c", "-o",
                                                   str(tools.OUT / "example-stops.o")], self.log)
        self.assertEqual(said.getvalue(), "host/example.c: the test did not compile cleanly\nwarning\n")

    def test_compile_failure_skips_link(self):
        for build, suffix in ((tools.build_test, ""), (tools.run_host_test, " cleanly")):
            with patch.object(tools, "game_cxx", return_value=[]), \
                    patch.object(tools, "run", return_value=self.failed) as run, \
                    contextlib.redirect_stdout(io.StringIO()) as said:
                self.assertIsNone(build("example.c", [], self.log))
            self.assertEqual(run.call_count, 1)
            self.assertEqual(said.getvalue(), "example.c: the test did not compile%s\nerror\n" % suffix)

    def test_link_failure_stops_both_builders(self):
        for build in (tools.build_test, tools.run_host_test):
            with patch.object(tools, "game_cxx", return_value=[]), \
                    patch.object(tools, "run", side_effect=[self.clean, self.failed]) as run, \
                    contextlib.redirect_stdout(io.StringIO()) as said:
                self.assertIsNone(build("example.c", ["device.o"], self.log))
            exe = tools.OUT / "example"
            run.assert_called_with(tools.LINK + [str(exe.with_suffix(".o")), "device.o"] +
                                   tools.LINK_LIBS + ["-o", str(exe)], self.log)
            self.assertEqual(said.getvalue(), "example.c: the test did not link\nerror\n")

    def test_checks_and_error_output(self):
        output = "done 1 failure\nPASS case first\nFAIL case second\nPASS incomplete\n"
        errors = "FAIL case diagnostic\n"
        checks = {"case": [("PASS", "first"), ("FAIL", "second")]}
        for stdout, status, expected in ((output, 1, checks), ("", "timeout", {})):
            with patch.object(tools, "run", return_value=self.clean), patch.object(Path, "write_text"), \
                    patch.object(tools, "run_test_program", return_value=(stdout, errors, status)):
                host = tools.run_host_test("example.c", [], self.log)
                game = tools.run_built(tools.OUT / "example", self.log)
            self.assertEqual(host, dict(checks=expected, done=bool(stdout), status=status, output=stdout))
            self.assertEqual(game, dict(host, output=stdout + "stderr: " + errors))

    def test_frame_checksum(self):
        self.assertEqual(tools.checksum(b""), 0x811c9dc5)
        self.assertEqual(tools.checksum(b"hello"), 0x4f9f2cab)


if __name__ == "__main__":
    unittest.main()
