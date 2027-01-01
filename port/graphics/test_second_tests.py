"""Check the graphics device choice and the order of the drawing thread test results (second_tests.py).
No program starts. The order test puts made-up results in the place of run_built.
It sets HALO2_PORT_ROOT because test_settings.fresh fails without it."""

import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.append(str(Path(__file__).resolve().parents[1]))
import second_tests


class SecondTests(unittest.TestCase):
    @patch.dict(os.environ, HALO2_PORT_ROOT="build/port/graphics/root")
    def test_mode_results_stay_in_order_after_a_failed_check(self):
        def fake_run_built(exe, log, env, tag, words):
            thread = env.get("HALO2_PORT_SECOND_THREAD")
            if words:
                self.assertEqual((thread, tag, words), ("check", "broken", ("broken",)))
                return dict(output="kept 1 changed 1\na vertex buffer", status=0, done=True)
            queued = int(bool(thread and env.get("HALO2_PORT_GRAPHICS")))
            kept = int(thread == "check")
            checks = [("PASS", "row")] * second_tests.SECOND_CHECKS
            if tag == "late":
                checks[0] = ("FAIL", "late row")
            output = f"backend vulkan\nqueued {queued} waits 0\nkept {kept} changed 0\n"
            output += "picture a\n" * second_tests.SECOND_PICTURES
            return dict(output=output, checks={"second": checks}, status=0, done=True)

        report = []
        with patch.object(second_tests, "build_test", return_value="second_test"), \
                patch.object(second_tests, "run_built", fake_run_built):
            self.assertEqual(second_tests.run_second_test([], [], report), 1)
        errors = [line for line in report if line.startswith("  ")]
        self.assertEqual(errors, ["  FAIL second: late row"])
        self.assertIn(", late):", report[report.index(errors[0]) - 1])
        lines = [line for line in report if "checks pass" in line]
        self.assertEqual(len(lines), len(second_tests.SECOND_MODES))
        for mode, line in zip(second_tests.SECOND_MODES, lines):
            self.assertIn(f", {mode}):", line)
        self.assertTrue(report[-1].endswith("found by the check"))

    @patch.dict(os.environ, HALO2_PORT_ROOT="build")
    def test_thread_unavailable_still_checks_pictures(self):
        """Dropping a picture must fail even when the thread could not start."""
        def run(exe, log, env, tag, words):
            """Return the synchronous result when a requested worker could not start."""
            output = "backend vulkan\nqueued 0 waits 0\nkept 0 changed 0\n"
            if env.get("HALO2_PORT_SECOND_THREAD") and env.get("HALO2_PORT_GRAPHICS"):
                output += "second thread unavailable\n"
            output += "picture a\n" * (second_tests.SECOND_PICTURES - (missing and tag == "late"))
            checks = [("PASS", "row")] * second_tests.SECOND_CHECKS
            return dict(output=output, checks={"second": checks}, status=0, done=True)

        for missing in (False, True):
            report = []
            with patch.object(second_tests, "build_test", return_value="test"), \
                    patch.object(second_tests, "run_built", run), patch.dict(second_tests.WATCHED, folder=True):
                self.assertEqual(second_tests.run_second_test([], [], report), int(missing), report)
            self.assertTrue(any("NOT RUN" in line for line in report))

    @patch.dict(os.environ, clear=True)
    def test_device_default_and_overrides(self):
        self.assertEqual(second_tests.vulkan_device(), second_tests.SOFTWARE_VULKAN_DEVICE)
        for value in ("test card", ""):
            os.environ["HALO2_PORT_VULKAN_DEVICE"] = value
            self.assertEqual(second_tests.vulkan_device(), value)


if __name__ == "__main__":
    unittest.main()
