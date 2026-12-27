"""Check how the graphics tools report build failures and test results, and verify the frame checksum.
The tests cover both runners without needing a console ABI or a driver."""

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
        for stdout, status, calls in ((output, 1, checks), ("", "timeout", {})):
            with patch.object(tools, "run", return_value=self.clean), patch.object(Path, "write_text"), \
                    patch.object(tools, "run_test_program", return_value=(stdout, errors, status)):
                host = tools.run_host_test("example.c", [], self.log)
                game = tools.run_built(tools.OUT / "example", self.log)
            self.assertEqual(host, dict(calls=calls, done=bool(stdout), status=status, output=stdout))
            self.assertEqual(game, dict(host, output=stdout + "stderr: " + errors))

    def test_frame_checksum(self):
        self.assertEqual(tools.checksum(b""), 0x811c9dc5)
        self.assertEqual(tools.checksum(b"hello"), 0x4f9f2cab)


if __name__ == "__main__":
    unittest.main()
