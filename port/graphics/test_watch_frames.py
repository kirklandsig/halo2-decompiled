"""Check what the watch reports when a saved picture matches a frame line."""

import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.append(str(Path(__file__).resolve().parents[1]))
import watch_tests as watch


class WatchFrames(unittest.TestCase):
    def test_numbered_frame(self):
        """The frame line gives dimensions and a checksum for the saved picture."""
        picture = (1, 1, b"\x01\x02\x03\xff")
        run = watch.FrameRun("headless", "number", "headless-number", None, {"HALO2_PORT_FRAME_NUMBER": "10"})
        lines = ["frame 10 1 1 %08x" % watch.checksum(picture[2])]
        with patch.object(watch, "picture_rows", return_value=picture):
            self.assertEqual(watch.check_saved_frame(run, lines, True),
                             (True, "the file matches drawn frame 10 in size and checksum"))

    @patch.dict(os.environ, HALO2_PORT_ROOT="build")
    def test_drawing_behind(self):
        """Both the saved file and the window picture are checked against a frame line."""
        picture = (1, 1, b"\x01\x02\x03\xff")
        result = dict(status=0, done=True, checks={"behind": [("PASS", "draw")] * watch.BEHIND_CHECKS},
                      output="frame 5 1 1 %08x" % watch.checksum(picture[2]))

        def run(test, log, env, mode):
            """Supply the file writer's notes for the run without a window."""
            if mode == "file":
                Path(env["HALO2_PORT_FRAME_FILE"] + ".txt").write_text("frame\t5\nsize\t1 x 1\n")
            return result

        report = []
        Path("build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir="build") as folder, patch.object(watch, "OUT", Path(folder)), \
                patch.object(watch, "build_test", return_value="test"), patch.object(watch, "run_built", run), \
                patch.object(watch, "picture_rows", return_value=picture):
            self.assertEqual(watch.run_behind_test([], [], report), 0)
        self.assertEqual(len(report), 2)
        for line in report:
            self.assertIn("size and checksum match frame 5", line)
            self.assertNotIn("byte for byte", line)


if __name__ == "__main__":
    unittest.main()
