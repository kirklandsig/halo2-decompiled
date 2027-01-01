"""Check picture test settings, diagnostics and gamma samples without a graphics device.
Some tests set HALO2_PORT_ROOT because test_settings.fresh fails without it. No program starts.
The gamma test creates temporary directories under build/port/graphics."""

import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.append(str(Path(__file__).resolve().parents[1]))
import picture_tests as pictures


class PictureTests(unittest.TestCase):
    @patch.dict(os.environ, HALO2_PORT_ROOT="build")
    def test_window_absent_requires_the_checks_but_no_picture(self):
        """A skipped display can still have a failed check or a stopped run."""
        import frame_tests as frames

        for done, state in ((True, "PASS"), (False, "PASS"), (True, "FAIL")):
            report = []
            test = frames.FrameTest("frame_test.cpp", report, False)
            with patch.object(frames, "picture_rows", return_value=None):
                run = frames.Run("stub", "headless-window").look(dict(
                    output="window 2 0 0 0 0 0\nframe 4 1 1 00000000", status=0, done=done,
                    checks={"frame": [(state, "one frame")]}))
            test.look_at(run)
            self.assertEqual(test.failed, not done or state == "FAIL", report)
            self.assertTrue(any("NOT RUN" in line for line in report))

    def test_saved_frame_reports_the_comparison_it_made(self):
        """The saved picture has only a size and a checksum to compare with."""
        from types import SimpleNamespace
        import watch_tests as watch

        run = SimpleNamespace(frame_file=None, kind="window", env={"HALO2_PORT_FRAME_NUMBER": "4"})
        with patch.object(watch, "picture_rows", return_value=(1, 1, b"abcd")):
            ok, message = watch.check_saved_frame(run, ["frame 4 1 1 %08x" % watch.checksum(b"abcd")], True)
        self.assertTrue(ok, message)
        self.assertIn("checksum", message)

    def test_numbered_checksums(self):
        lines = ["water 12 abcdef01", "combine 2 12345678", "water 0 12345678", "water 1 abcdef01",
                 "water 1 1234567", "water 2 ABCDEF01", "water 3 12345678 more", "water ? 00000000"]
        self.assertEqual(pictures.numbered_checksums(lines, "water"), ["abcdef01", "12345678", "abcdef01"])
        self.assertEqual(pictures.numbered_checksums(lines, "spread"), [])
        self.assertEqual(pictures.numbered_checksums(lines[2:], "water", sequential=True), ["12345678", "abcdef01"])
        self.assertEqual(pictures.numbered_checksums(lines[2:4] + lines[3:4], "water", sequential=True), [])

    def test_named_checks(self):
        result = dict(status=0, done=True, checks={"merge": [("PASS", "a"), ("FAIL", "b"), ("FAIL", "c")]})
        failures = ["  FAIL merge: b", "  FAIL merge: c"]
        self.assertEqual(pictures.picture_check_results(result, pictures.MERGE_TEST, 3), (1, 2, failures))
        self.assertEqual(pictures.picture_check_results(result, pictures.MERGE_TEST, 4),
                         (1, 2, failures + ["merge_test.cpp: 3 checks, not the 4 it has"]))
        for status, done in ((0, False), (1, True), ("timeout", False)):
            result.update(status=status, done=done)
            self.assertEqual(pictures.picture_check_results(result, pictures.MERGE_TEST, 4),
                             (1, 2, failures + ["merge_test.cpp: stopped early or failed (exit %s)" % status]))

    def test_missing_checks(self):
        result = dict(status=0, done=True, checks={"other": [("PASS", "a")]})
        self.assertEqual(pictures.picture_check_results(result, pictures.OUTSIDE_TEST, 6),
                         (0, 0, ["outside_test.cpp: 0 checks, not the 6 it has"]))

    @patch.dict(os.environ, HALO2_PORT_ROOT="build")
    def test_scene_reports_and_skips(self):
        for name, runner, subject, scene, summary, checks, frames in (
                ("outside", pictures.run_outside_test, "triangles outside the draw's rectangle",
                 "outside 1: 4 triangles left out, 3 draws\noutside 2: 5 triangles left out, 1 draws",
                 "triangles outside the draw's rectangle left out (outside_test.cpp, %s): "
                 "9 triangles and 4 whole draws; 12 checks pass, 0 fail", pictures.OUTSIDE_CHECKS, pictures.OUTSIDE_FRAMES),
                ("stipple", pictures.run_stipple_test, "the stipple's holes", "stipple 12 holes",
                 "the stipple's holes (stipple_test.cpp, %s): 7 checks pass, 0 fail; 12 holes", pictures.STIPPLE_CHECKS,
                 pictures.STIPPLE_FRAMES)):
            for compared, status in ((frames - 1, 1), (frames, 0)):
                def run(test, objs, log, env, tag):
                    backend = "vulkan" if tag == "vulkan-check" else "headless"
                    output = "backend %s\n%s\nframes checked %d, different 0" % (backend, scene, compared)
                    return dict(status=0, done=True, checks={name: [("PASS", "draw")] * checks}, output=output)

                report = []
                with patch.object(pictures, "run_test", run):
                    self.assertEqual(runner([], [], report), status)
                self.assertEqual(report, [
                    summary % "headless",
                    "%s (%s_test.cpp, vulkan): NOT RUN: no Vulkan here" % (subject, name),
                    summary % "vulkan-check" + "; frames compared %d, different 0" % compared])
            def crash(test, objs, log, env, tag):
                if tag == "vulkan":
                    return dict(status=-11, done=False, checks={}, output="")
                return run(test, objs, log, env, tag)

            with patch.object(pictures, "run_test", crash):
                self.assertEqual(runner([], [], []), 1)
            report = []
            with patch.object(pictures, "run_test", return_value=None):
                self.assertEqual(runner([], [], report), 1)
            self.assertEqual(report, [name + "_test.cpp: did not build"])

    @patch.dict(os.environ, HALO2_PORT_ROOT="build")
    def test_incomplete_depth_and_water_reports(self):
        result = dict(status=1, done=False, checks={"depth": [("FAIL", "surface")], "water": [("FAIL", "texel")]},
                      output="backend headless\ndepth row 7\nwater 0 12345678\nbrought back 0")
        report = []
        with patch.object(pictures, "run_test", return_value=result), \
                patch.object(pictures, "DEPTH_MODES", (("headless", {}),)), patch.object(pictures, "DEPTH_SOFT_MODES", ()):
            self.assertEqual(pictures.run_depth_test([], [], report), 1)
        self.assertEqual(report, [
            "equal-depth passes (depth_test.cpp, headless): 0 checks pass, 1 fail; FAIL 0 of 6 checks pass; "
            "stopped early or failed (exit 1)", "  FAIL depth: surface", "    row 7"])
        report = []
        with patch.object(pictures, "build_test", return_value="test"), patch.object(pictures, "run_built", return_value=result), \
                patch.object(pictures, "WATER_MODES", ("headless",)):
            self.assertEqual(pictures.run_water_test([], [], report), 1)
        self.assertEqual(report, [
            "the water (water_test.cpp, headless): 0 checks pass, 1 fail; 1 pictures, 0 brought back",
            "  FAIL water: texel", "water_test.cpp: stopped early or failed (exit 1)"])

    @patch.dict(os.environ, HALO2_PORT_ROOT="build")
    def test_depth_loops_keep_their_form(self):
        """Check that the four- and eight-pixel runs each request a comparison with bands drawn one pixel at a time.
        They override the checks that the mock supplies to force one pixel at a time.
        The ordinary headless run keeps those checks in this test."""
        environments = {}

        def run(test, objs, log, env, tag):
            environments[tag] = env
            return dict(status=0, done=True, checks={"depth": [("PASS", "surface")] * pictures.DEPTH_CHECKS},
                        output="backend headless\n")

        asked = {"HALO2_PORT_PIXEL_PLAN": "check", "HALO2_PORT_RASTER_BAND": "check"}
        with patch.object(pictures.test_settings, "without", lambda *_, **__: dict(asked)), patch.object(pictures, "run_test", run):
            pictures.run_depth_test([], [], [])
        for tag, wide in (("headless-eight", "check"), ("headless-four", "check4")):
            self.assertLessEqual({"HALO2_PORT_PIXEL_PLAN": "1", "HALO2_PORT_RASTER_BAND": "1", "HALO2_PORT_PIXEL_WIDE": wide}.items(),
                                 environments[tag].items())
        self.assertLessEqual(asked.items(), environments["headless"].items())

    @patch.dict(os.environ, HALO2_PORT_ROOT="build", HALO2_PORT_VULKAN_DEVICE="test")
    def test_picture_modes(self):
        environments = {}

        def run(test, log, env, tag, words=()):
            environments[tag] = env
            return dict(status="timeout", done=False, output="", checks={})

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

    def test_ramp_reads_only_rgb_at_each_center(self):
        pixels = bytearray(640 * 101 * 4)
        for x, red in zip((80, 240, 400, 560), (1, 2, 3, 4)):
            start = (640 * 100 + x) * 4
            pixels[start:start + 4] = bytes([5, 6, red, 255])
        self.assertEqual(pictures.ramp_samples((640, 101, pixels)), ["010605", "020605", "030605", "040605"])
        self.assertEqual(pictures.ramp_samples((640, 101, b"")), [""] * 4)

    @patch.dict(os.environ, HALO2_PORT_ROOT="build")
    def test_gamma_paths(self):
        no_ramp = 1
        gamma_0_9 = 2
        gamma_1_0 = 3
        first_slot_after_wrap = 64
        expected_frames = (no_ramp, gamma_0_9, gamma_1_0, first_slot_after_wrap)

        def run(test, log, env, tag):
            if test == pictures.SIDES_TEST:
                return dict(status=0, done=True, output=backend, checks={"twosided": [("PASS", "side")] * pictures.SIDES_CHECKS})
            frames.append(tag)
            return dict(status=0, done=True, output="shown " + env["HALO2_PORT_FRAME_NUMBER"] + " 000000" * 4)

        pictures.OUT.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=pictures.OUT) as folder, patch.object(pictures, "OUT", Path(folder)), \
                patch.object(pictures, "build_test", lambda test, *_: test), patch.object(pictures, "run_built", run), \
                patch.object(pictures, "picture_rows", return_value=(640, 101, bytes(640 * 101 * 4))):
            for backend, paths in (("backend headless", ["headless"]), ("backend vulkan", ["headless", "vulkan"])):
                frames = []
                self.assertEqual(pictures.run_sides_test([], [], []), 0)
                self.assertCountEqual(frames, [f"{path}-{frame}" for path in paths for frame in expected_frames])


if __name__ == "__main__":
    unittest.main()
