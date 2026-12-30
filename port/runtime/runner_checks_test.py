"""Check the runtime test runners and their failure reports without starting a 32-bit program.

The Windows tests also check that launches have separate settings.
The Linux tests check the C library version limit and that the launcher
writer refuses to overwrite its source or write to a named pipe.

    python3 -B port/runtime/runner_checks_test.py
"""

import contextlib
import io
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

import saves_test
import test_tools
import windows_start_tests as startup
import windows_tests
# linux/test.py puts its own folder on the path for the imports that follow.
from linux import test as linux_tests
import folder
import older_linux_checks
import play_checks


class WindowsReports(unittest.TestCase):
    def test_thread_lists(self):
        main = ("port windows: thread 0x00000001 (the main thread) at 0x00000002 (image base 0x00000000); "
                "stack pointer 0x00000003, top unknown; stack words: " + startup.THREAD_MARK)
        end = "port windows: the threads' places end (lines written: 1)"
        limit = ("port windows: the threads at the time limit: 1 (the time limit's own two left out), "
                 "each held still in turn; up to 1 stack words each, from the stack pointer up")
        request = ("port windows: the threads at request 1: 1 (the requests' own thread left out), "
                   "each held still in turn; up to 1 stack words each, from the stack pointer up")
        self.assertEqual(startup.thread_places_problems([limit, main, end]), [])
        empty = main.replace(startup.THREAD_MARK, "none (no complete aligned word within the known stack bounds)")
        self.assertEqual(startup.thread_places_problems([limit, empty, end]), [])
        self.assertEqual(startup.thread_places_problems([limit, main + " 0x00000004", end]),
                         ["the threads' places: 1 lines give more than 1 words"])
        self.assertEqual(startup.request_places_problems([request, main, end], 1), [])

        bad = "port windows: thread incomplete"
        self.assertEqual(startup.thread_places_problems([limit, main, bad, end]), [
            "the threads' places: 1 said before them, 2 lines, 1 said after them",
            "the threads' places: 1 lines not in their form, the first: " + bad])
        self.assertEqual(startup.request_places_problems([request, bad], 1), [
            "request 1: 1 said before the places, 1 lines, None said after them",
            "request 1: 1 lines not in their form, the first: " + bad,
            "request 1: the main thread not listed once",
            "request 1: no line holds the marked thread's word"])

    def test_import_names(self):
        names = ["__imp__Sleep@4", "__imp___other@8", "__imp__3rd@12", "_own@4", "__imp__plain"]
        with mock.patch.object(test_tools, "symbols", return_value=names):
            self.assertEqual(windows_tests.call_sizes(["one"], False, "__imp__"), {"Sleep": 4})
            self.assertEqual(windows_tests.call_sizes(["one"], False, "__imp__", require_letter=False),
                             {"Sleep": 4, "_other": 8, "3rd": 12})

    def test_launch_environments_are_independent(self):
        env = {"HALO2_PORT_ROOT": "test", "PORT_TEST_PROGRAM": "program", "WINEDEBUG": "-all"}
        first = startup.without_port_settings(env)
        first["WINEDEBUG"] = "trace"
        self.assertEqual(startup.without_port_settings(env), {"PORT_TEST_PROGRAM": "program", "WINEDEBUG": "-all"})
        self.assertIn("HALO2_PORT_ROOT", env)

    def test_settings_change_under_wine(self):
        build = mock.Mock(out=test_tools.ROOT / "build", wine="wine", env={})
        program = build.out / "settings_change_test.exe"
        summary = "the changes to the settings file: 12 checks, 0 failed\n"
        for output, code, failed in [(summary, 0, False), (summary, 1, True), ("", 0, True),
                                     (summary.replace("12 checks", "0 checks"), 0, True),
                                     ("FAIL edit\n" + summary.replace("0 failed", "1 failed"), 1, True)]:
            with self.subTest(output=output, code=code), \
                    mock.patch.object(test_tools, "run_under_wine", return_value=(output, code)) as run:
                part = windows_tests.run_settings_change(build, program)
                wine, exe, folder = run.call_args.args[0]
                self.assertEqual((wine, exe), ("wine", str(program)))
                self.assertIn(" ", pathlib.PureWindowsPath(folder).name)
                self.assertEqual(part.failed, failed)
                self.assertEqual((part.programs, part.runs), (1, 1))
                if not failed:
                    self.assertEqual((part.passed, part.checks), (12, 12))
                if "FAIL edit" in output:
                    self.assertIn("FAIL edit", "\n".join(part.lines))

    def test_wine_report(self):
        part, results = test_tools.Part(), test_tools.Results()
        results.read("PASS one first\nPASS two second\nFAIL two third\n")
        windows_tests.report_wine_run(part, "family", 1, results, ["first note", "last note"])
        windows_tests.report_wine_run(part, "host", 0, test_tools.Results())
        self.assertEqual(part.lines, [
            "family under Wine (exit 1): 2 of 3 checks pass; 1 calls pass all theirs (one); failing: two; first note; last note",
            "  FAIL two: third",
            "host under Wine (exit 0): 0 of 0 checks pass; 0 calls pass all theirs ()"])


class LinuxChecks(unittest.TestCase):
    def setUp(self):
        self.build = test_tools.ROOT / "build"
        self.build.mkdir(exist_ok=True)

    def test_no_settings_after_failed_launch(self):
        with tempfile.TemporaryDirectory(dir=self.build) as scratch:
            def failed(play, *args, **kwargs):
                play.status, play.settings, play.said, play.window_text = 1, None, "launch failed", ""
                play.given = {}
                return play

            with mock.patch.object(play_checks, "OUT", pathlib.Path(scratch)), \
                    mock.patch.object(play_checks, "with_runtime", return_value=""), \
                    mock.patch.object(play_checks.Play, "start", failed):
                checks = play_checks.alone_checks("sh")
            failures = [what for what, good in checks if not good]
            self.assertEqual(len(failures), len(checks) - 1)  # only the build succeeded
            self.assertTrue(all("launch failed" in what for what in failures))

    def test_save_steps_on_a_slow_host(self):
        with tempfile.TemporaryDirectory(dir=self.build) as scratch:
            part = saves_test.Part("steps", [], {}, pathlib.Path(scratch), "", test_tools.mark_test_root)
            program = mock.Mock()
            (part.root / "lines.txt").write_text("done ok\n")

            def wait(timeout=None):
                if timeout is not None and timeout < 144:
                    raise subprocess.TimeoutExpired("save", timeout)
                return 0

            program.wait.side_effect = wait
            with mock.patch.object(part, "begin", return_value=program):
                self.assertEqual(part.start("steps")[1], 0)
                self.assertEqual(part.start("cut")[1], "timeout")

    def test_folder_usage_without_docstring(self):
        usage = "    python3 port/runtime/linux/folder.py FOLDER PROGRAM\n"
        self.assertIn(usage, folder.__doc__)
        errors = io.StringIO()
        with mock.patch.object(folder, "__doc__", None), mock.patch.object(sys, "argv", ["folder.py"]), \
                contextlib.redirect_stderr(errors):
            self.assertEqual(folder.main(), 2)
        self.assertEqual(errors.getvalue(), usage)

    def test_library_version(self):
        for image, good in ((b"", False), (b"GLIBC_2.0", True), (b"GLIBC_2.34", True),
                            (b"GLIBC_2.35 GLIBC_2.9", False)):
            self.assertEqual(older_linux_checks.check_library_version(image)[1], good, image)

    def test_launcher_cannot_overwrite_its_source_or_a_pipe(self):
        with tempfile.TemporaryDirectory(dir=self.build) as scratch:
            here = pathlib.Path(scratch)
            source = here / "play.sh"
            source.write_text("#!/bin/sh\nbuild=\n")
            target = here / "launcher"
            target.symlink_to(source)
            with mock.patch.object(folder, "HERE", here):
                with self.assertRaises(shutil.SameFileError):
                    folder.write_launcher(target, "test")
                target.unlink()
                os.mkfifo(target)
                # A reader keeps the test from hanging if the writer misses the pipe.
                with os.fdopen(os.open(target, os.O_RDONLY | os.O_NONBLOCK), "rb"):
                    with self.assertRaises(shutil.SpecialFileError):
                        folder.write_launcher(target, "test")

    def test_failure_order(self):
        output = io.StringIO()
        with mock.patch.multiple(linux_tests, SHELLS=("sh",), OUT=mock.Mock(exists=lambda: False),
                                 text_problems=lambda: [], older_linux_checks=lambda: [],
                                 check_pc_checks=lambda shell, names: (["pc"], 1),
                                 play_checks=lambda shell: [("ok", True), ("play", False)],
                                 report_checks=lambda shell: [("report", False)]), \
                mock.patch.object(linux_tests.test_settings, "own"), mock.patch.object(sys, "argv", ["test.py"]), \
                contextlib.redirect_stdout(output):
            self.assertEqual(linux_tests.main(), 1)
        self.assertEqual(output.getvalue().splitlines()[-4:],
                         ["FAIL: sh: pc", "FAIL: sh: play", "FAIL: sh: report", "3 fail"])


if __name__ == "__main__":
    unittest.main()
