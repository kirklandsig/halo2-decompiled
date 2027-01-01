"""Check pixel_test's visibility log without starting the device."""
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import Mock

sys.path.append(str(Path(__file__).resolve().parents[1]))
from frame_tests import FrameTest, SWIZZLED_CHECK_MODE, SWIZZLED_OPEN_MODE, WAITS_MODE


class VisibilityLogTests(unittest.TestCase):
    def test_four_counts(self):
        """Both depth tests end before either read. One query is still pending. The alpha tests reuse slot zero."""
        log = """what	frame	index	serial	pixels	software	queries out	draws	triangles	drawn
end	4	13	1	0	0	1	1	2	1
end	4	23	2	2800	2800	0	1	2	1
read	4	23	2	2800	2800	0	1	2	1
read	4	13	1	60800	60800	0	1	2	1
end	4	0	3	0	0	2	2	4	2
read	4	0	3	1024	1024	0	2	4	2
end	4	0	4	0	0	2	2	4	2
read	4	0	4	512	512	0	2	4	2
"""
        for before, after in (("", ""), ("1024", "512"), ("512", "511"), ("2\t4\t2", "1\t2\t1")):
            with self.subTest(before=before):
                run = SimpleNamespace(mode="headless", visibility_log=Mock())
                run.visibility_log.read_text.return_value = log.replace(before, after)
                frame = FrameTest("pixel_test.cpp", [], False)
                frame.visibility(run)
                self.assertEqual(frame.failed, bool(before), frame.report)
                self.assertEqual(frame.visibility_late[run.mode], None if before else 3)

    def test_queued_counts(self):
        """A missing or failed log cannot establish that every count arrived on time."""
        counts = {"headless": [1, 0, 0, 0], WAITS_MODE: [0] * 4, SWIZZLED_CHECK_MODE: [1, 0, 1, 0],
                  SWIZZLED_OPEN_MODE: [1, 0, 0, 0]}
        for plain, waited in ((4, 0), (None, 0), (4, None), (4, 1)):
            with self.subTest(plain=plain, waited=waited):
                frame = FrameTest("pixel_test.cpp", [], False)
                frame.visibility_late = {"headless": plain, WAITS_MODE: waited}
                frame.queued_copies(counts)
                self.assertEqual(frame.failed, plain is None or waited != 0, frame.report)
                if not frame.failed:
                    self.assertIn("4 of the 4 visibility tests", frame.report[0])


if __name__ == "__main__":
    unittest.main()
