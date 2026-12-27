"""Exercise the sound tests' failure reports and boundaries without a device or a compiler.

    python3 port/sound/sound_checks_test.py
"""
from pathlib import Path
import struct
import sys
from types import SimpleNamespace
import unittest

sys.path.append(str(Path(__file__).resolve().parents[1]))  # port/probe.py and port/test_settings.py
from test_bench import Recording
from test_clock import threads_match
from test_levels import first_audible_frame
from test_lost_hosts import Steps
from test_numbers import count_returns
from test_outputs import replay_problems
from test_queue import Drifted, sent_in_order, split_dry_spells
from test_reference import PHASE_UNIT, check_spans, interpolated_tone
from test_runs import LONGEST_HOLD_UP_US, numbered
from test_speakers import first_nonzero
from test_windows import WindowsBench


class SoundChecks(unittest.TestCase):
    def test_threads(self):
        for live in (True, False):
            self.assertTrue(threads_match(["none"] * 3, live))
            self.assertFalse(threads_match(["1", "2", "3"], live))
            self.assertEqual(threads_match(["1", "2", "2"], live), live)
            self.assertEqual(threads_match(["1", "1", "1"], live), not live)

    def test_first_audible_frame(self):
        result = SimpleNamespace(stdout="", stderr="")
        for data, first in ((b"", 0), (bytes(8), 2), (struct.pack("<4h", 0, 0, 0, -1), 1)):
            self.assertEqual(first_audible_frame(Recording(result, data, 2)), first)

    def test_first_sample_on_one_speaker(self):
        self.assertEqual(first_nonzero([]), 0)
        self.assertEqual(first_nonzero([0, 0]), 2)
        self.assertEqual(first_nonzero([0, -1]), 1)

    def test_output_lost_during_second_write(self):
        run = SimpleNamespace(stdout=["OPEN 1 1 0 2", "WROTE 1 0 480 1", "WROTE 2 480 960 0"],
                              numbers=lambda: [], counts=lambda kind: (0, 0), stderr=[])
        steps = Steps(run, "alsa")
        steps.expect_active_writes()
        self.assertEqual(steps.problems, ["opened, then active: [True, True, False], not [True, True, True]"])

    def test_return_threshold(self):
        self.assertEqual(count_returns([], 0), 0)
        self.assertEqual(count_returns([1000, -100, 10, -11, 0], 1), 2)

    def test_replay_reports_frames_before_calls(self):
        run = SimpleNamespace(data=numbered(1), plain_calls=lambda: ["close 1"])
        for kind in ("alsa", "pulse", "windows"):
            self.assertEqual(replay_problems(run, kind, numbered(2)), ["other frames from 1 on", "calls ['close 1']"])

    def test_numbered_frames(self):
        self.assertEqual(sent_in_order(SimpleNamespace(data=b""), 0), [])
        run = SimpleNamespace(data=numbered(2) + numbered(1))
        self.assertEqual(sent_in_order(run, 3), ["3 frames taken of 3, the first wrong one 2"])

    def test_repeats_corrections_and_skips(self):
        run = SimpleNamespace(numbers=lambda: [0, 0, 1, 5, 7], counts=lambda kind: (0, 3),
                              spells=lambda kind: [], stderr=[])
        seen = Drifted(run, "alsa", 0)
        self.assertEqual((seen.repeated, seen.left_out, seen.skipped), (1, 1, 3))
        self.assertEqual(seen.skips, [(2, 1)])

    def test_dry_spells_at_limit(self):
        short = (LONGEST_HOLD_UP_US - 1, 0, 0, 0)
        long = (LONGEST_HOLD_UP_US, 0, 0, 0)
        self.assertEqual(split_dry_spells([]), ([], []))
        self.assertEqual(split_dry_spells([long, short, long]), ([long, long], [short]))

    def test_interpolation_preserves_fractions(self):
        self.assertEqual(interpolated_tone(16 * PHASE_UNIT + PHASE_UNIT // 1024), 0.5)
        self.assertEqual(interpolated_tone(32 * PHASE_UNIT + PHASE_UNIT // 2), 8192 - 256)

    def test_first_wrong_frame_can_be_zero(self):
        results = {}
        check_spans(results.__setitem__, ["SPAN a 0 2", "SPAN b 2 1"], [(0, 1), (3, 0), (0, 1)],
                    {"a": [(0, 0), (0, 0)], "b": [(0, 0)]}, tolerance=1, exact=("a",))
        self.assertEqual(results, {"a": ["frame 0 is (0, 1), not (0, 0)"], "b": []})

    def test_windows_object_name(self):
        bench = SimpleNamespace(folder=Path("obj"), build=lambda command: None, port_cc=[])
        self.assertEqual(WindowsBench.compile(bench, "sound/file.name.c"), Path("obj/file.name.obj"))


if __name__ == "__main__":
    unittest.main()
