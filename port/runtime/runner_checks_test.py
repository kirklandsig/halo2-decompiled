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
import sys
import tempfile
import unittest
from unittest import mock

import test_tools
import windows_start_tests as startup
import windows_tests
# This import comes before the next two: linux/test.py puts its own folder on the
# path, and they are in it.
from linux import test as linux_tests
import folder
import older_linux_checks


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

    def test_launch_environments_are_independent(self):
        env = {"HALO2_PORT_ROOT": "test", "PORT_TEST_PROGRAM": "program", "WINEDEBUG": "-all"}
        first = startup.without_port_settings(env)
        first["WINEDEBUG"] = "trace"
        self.assertEqual(startup.without_port_settings(env), {"PORT_TEST_PROGRAM": "program", "WINEDEBUG": "-all"})
        self.assertIn("HALO2_PORT_ROOT", env)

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
    def test_library_version(self):
        for image, good in ((b"", False), (b"GLIBC_2.0", True), (b"GLIBC_2.34", True),
                            (b"GLIBC_2.35 GLIBC_2.9", False)):
            self.assertEqual(older_linux_checks.check_library_version(image)[1], good, image)

    def test_launcher_cannot_overwrite_its_source_or_a_pipe(self):
        build = test_tools.ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as scratch:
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
