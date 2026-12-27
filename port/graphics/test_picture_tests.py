"""Check picture test settings, diagnostics and gamma samples without a graphics device."""

import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.append(str(Path(__file__).resolve().parents[1]))
import picture_tests as pictures


class PictureTests(unittest.TestCase):
    def test_named_checks(self):
        result = dict(status=0, done=True, calls={"merge": [("PASS", "a"), ("FAIL", "b"), ("FAIL", "c")]})
        failures = ["  FAIL merge: b", "  FAIL merge: c"]
        self.assertEqual(pictures.picture_check_results(result, pictures.MERGE_TEST, 3), (1, 2, failures))
        self.assertEqual(pictures.picture_check_results(result, pictures.MERGE_TEST, 4),
                         (1, 2, failures + ["merge_test.cpp: 3 checks, not the 4 it has"]))
        for status, done in ((0, False), (1, True), ("timeout", False)):
            result.update(status=status, done=done)
            self.assertEqual(pictures.picture_check_results(result, pictures.MERGE_TEST, 4),
                             (1, 2, failures + ["merge_test.cpp: stopped early or failed (exit %s)" % status]))

    def test_missing_checks(self):
        result = dict(status=0, done=True, calls={"other": [("PASS", "a")]})
        self.assertEqual(pictures.picture_check_results(result, pictures.OUTSIDE_TEST, 6),
                         (0, 0, ["outside_test.cpp: 0 checks, not the 6 it has"]))

    @patch.dict(os.environ, HALO2_PORT_ROOT="build", HALO2_PORT_VULKAN_DEVICE="test")
    def test_picture_modes(self):
        environments = {}

        def run(test, log, env, tag, words=()):
            environments[tag] = env
            return dict(status="timeout", done=False, output="", calls={})

        with patch.object(pictures, "build_test", return_value="test"), patch.object(pictures, "run_built", run):
            pictures.run_spread_test([], [], [])
            self.assertNotIn("HALO2_PORT_GRAPHICS", environments["headless-mean"])
            self.assertNotIn("HALO2_PORT_GRAPHICS", environments["one-read"])
            self.assertEqual(environments["one-read"]["HALO2_PORT_PIXEL_SPREAD"], "0")
            checked = environments["vulkan-check-one-read"]
            self.assertEqual(checked["HALO2_PORT_GRAPHICS_CHECK"], "1")
            self.assertEqual(checked["HALO2_PORT_PIXEL_SPREAD"], "0")
            environments.clear()
            pictures.run_division_test([], [], [])
            self.assertNotIn("HALO2_PORT_GRAPHICS", environments["headless"])
            self.assertEqual(environments["vulkan"]["HALO2_PORT_GRAPHICS"], "vulkan")
            self.assertEqual(environments["vulkan"]["HALO2_PORT_VULKAN_DEVICE"], "test")
            self.assertNotIn("HALO2_PORT_GRAPHICS_CHECK", environments["vulkan"])

    def test_ramp_reads_only_rgb_at_each_centre(self):
        pixels = bytearray(640 * 101 * 4)
        for x, red in zip((80, 240, 400, 560), (1, 2, 3, 4)):
            start = (640 * 100 + x) * 4
            pixels[start:start + 4] = bytes([5, 6, red, 255])
        self.assertEqual(pictures.ramp_samples((640, 101, pixels)), ["010605", "020605", "030605", "040605"])
        self.assertEqual(pictures.ramp_samples((640, 101, b"")), [""] * 4)

    @patch.dict(os.environ, HALO2_PORT_ROOT="build")
    def test_gamma_paths(self):
        def run(test, log, env, tag):
            if test == pictures.SIDES_TEST:
                return dict(status=0, output=backend, calls={"twosided": [("PASS", "side")] * pictures.SIDES_CHECKS})
            frames.append(tag)
            return dict(status=0, output="shown " + env["HALO2_PORT_FRAME_NUMBER"] + " 000000" * 4)

        pictures.OUT.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=pictures.OUT) as folder, patch.object(pictures, "OUT", Path(folder)), \
                patch.object(pictures, "build_test", lambda test, *_: test), patch.object(pictures, "run_built", run), \
                patch.object(pictures, "picture_rows", return_value=(640, 101, bytes(640 * 101 * 4))):
            for backend, paths in (("backend headless", ["headless"]), ("backend vulkan", ["headless", "vulkan"])):
                frames = []
                self.assertEqual(pictures.run_sides_test([], [], []), 0)
                self.assertCountEqual(frames, [f"{path}-{frame}" for path in paths for frame in (1, 2, 3, 64)])


if __name__ == "__main__":
    unittest.main()
