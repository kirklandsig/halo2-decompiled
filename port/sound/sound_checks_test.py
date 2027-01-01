"""Exercise the sound tests' failure reports and boundaries without a device or a compiler.

    python3 port/sound/sound_checks_test.py
"""
import contextlib
import io
import math
from pathlib import Path
import struct
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.append(str(Path(__file__).resolve().parents[1]))  # port/probe.py and port/test_settings.py
import test as sound_test
from test_bench import Recording, c_source_names, linux_link_command
from test_build import LINK, RESET_COUNTER, inventory
from test_clock import device_offsets, device_problems, sound_problems, split_devices, threads_match
from test_levels import first_audible_frame
from test_lost_hosts import (
    BEFORE_SECOND_WRITE_FRAMES, RUN_FRAMES, UNANSWERED, Steps, auto_waits_runs, failing_host_runs, found_line, host_away, left_behind,
    lost_device, lost_device_runs, lost_line, write_held_up)
from test_numbers import count_returns, decay_time
from test_outputs import check_silent_outputs, messages_unless, mixer_through, replay_problems, start_follow_tests
from test_queue import Drifted, SETTING_FRAMES, queue_setting, reported, sent_in_order, split_dry_spells
from test_reference import PHASE_UNIT, check_spans, interpolated_tone
from test_runs import Checks, HOLD_UPS_TOTAL_US, LONGEST_HOLD_UP_US, OutputRun, hold_up_problems, numbered, wrapped_product_modulo
from test_speakers import first_nonzero
from test_windows import WindowsBench


def alsa_steps(stdout, numbers=(), stderr=()):
    """Parse a stand-in ALSA run with the given output and frame numbers and no reported drops."""
    run = SimpleNamespace(stdout=stdout, numbers=lambda: numbers, counts=lambda kind: (0, 0), stderr=stderr)
    return Steps(run, "alsa")


class SoundChecks(unittest.TestCase):
    def test_only_with_a_word_that_fits_no_part(self):
        """--only refuses such a word before anything is built, and lists the names of the parts."""
        for words, unknown in (["ecco"], "ecco"), (["echo", "ecco"], "ecco"), (["echo", "music"], None):
            with self.subTest(words=words), patch.object(sys, "argv", ["test.py", "--only", *words]), \
                    patch.object(sound_test, "measure", return_value=([], True)) as measure, \
                    patch.object(sound_test.test_settings, "own"), patch.object(sound_test.Path, "mkdir"), \
                    patch.object(sound_test.Path, "open"), patch.object(sound_test.Path, "write_text"), \
                    contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()) as errors:
                try:
                    status = sound_test.main()
                except SystemExit as end:
                    status = end.code
                self.assertEqual((bool(status), measure.called), (bool(unknown), not unknown))
                for name in (unknown, "the rooms' echo", "thread priorities") if unknown else ():
                    self.assertIn(name, errors.getvalue())

    def test_reset_counter_can_come_from_any_caller(self):
        header = "struct IDirectSoundStream {\n};\nstruct XWmaFileMediaObject {\n};"
        with patch("test_build.symbols", side_effect=[set(), {RESET_COUNTER}, set(), set()]), \
                patch("test_build.check_source_calls"):
            self.assertEqual(inventory(header, None, ["first", "second"], None), ({}, set()))
            with self.assertRaisesRegex(RuntimeError, "none of the compiled callers references the reset counter"):
                inventory(header, None, ["first", "second"], None)

    def test_retry_keeps_unmatched_failures_until_a_clean_run(self):
        first, later = Checks("output"), Checks("output")
        first("open")
        first("write", ["stalled"])
        first("close", ["late"])
        later("write")
        later("drain", ["stalled"])
        first.take(later, .05)
        self.assertEqual(first.passed, ["open", "write"])
        self.assertEqual(first.failed, ["close: late", "drain: stalled"])
        self.assertEqual(first.again, ["output: run again after a hold-up of 50 ms: write: stalled"])
        retry = Checks("output")
        first.take(retry, .05)
        self.assertEqual(first.failed, ["close: late", "drain: stalled"])
        retry("write")
        retry.not_run = "no device"
        first.take(retry, .05)
        self.assertEqual(first.failed, ["close: late", "drain: stalled"])
        retry.not_run = None
        first.take(retry, .05)
        self.assertEqual(first.failed, [])
        self.assertEqual(len(first.again), 3)

    def test_single_frame_has_no_gap(self):
        """Accept one frame and still catch a gap between two frames."""
        steps = alsa_steps([], [0])
        steps.plays_to(1, whole=True)
        self.assertEqual(steps.problems, [])
        gap = alsa_steps([], [0, 2])
        gap.plays_to(3, whole=True)
        self.assertTrue(gap.problems)

    def test_silent_decay(self):
        """A silent recording has no measurable decay time."""
        self.assertEqual(decay_time([0] * 7200, 0), 0)

    def test_wall_clock_label(self):
        """The wall offset applies from before open to after the last write."""
        args, _, judge = next(c for c in failing_host_runs("alsa") if "wall:20" in c[0])
        self.assertLess(args.index("wall:20"), args.index("open"))
        run = SimpleNamespace(stdout=["OPEN 1 1 0 2", "WROTE 1 0 1 1"], stderr=[], counts=lambda kind: (0, 0),
                              numbers=lambda: [0], spells=lambda kind: [])
        self.assertIn("20 s ahead", judge(run, "alsa")[0])

    def test_link_order(self):
        command = linux_link_command("test", ["driver.o", "device.o"], ["sound_now", "free"])
        self.assertEqual(command, LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-o", "test",
                                          "driver.o", "device.o", "-lpthread", "-lm", "-ldl"])

    def test_device_sources(self):
        folder = SimpleNamespace(glob=lambda pattern: map(Path, ("waits.c", "waits_test.c", "outputs_test_wave.c",
                                                                 "voice_source.c", "buffer.c")))
        self.assertEqual(c_source_names(folder), ["buffer", "voice_source", "waits"])
        self.assertEqual(c_source_names(folder, omit=("voice_source",)), ["buffer", "waits"])

    def test_only_incomplete_sounds_count_as_cut(self):
        a, b, c = (bytes([i]) * 48 for i in range(1, 4))
        with patch("test_clock.clock_sounds", return_value={"a": a, "b": b, "c": c}):
            self.assertEqual(sound_problems(b + a + c), (["the sounds out of order"], 0))
            self.assertEqual(sound_problems(a + a + b + c[:43]), (["a twice", "c not whole (10 of 12 frames)"], 1))
            self.assertEqual(sound_problems(b"")[1], 3)

    def test_unsigned_product_wraps_before_remainder(self):
        self.assertEqual(wrapped_product_modulo(65536, 65537, 1000), 536)

    def test_optional_clock_change(self):
        cases = ((0, 60, "off", None), (-1000, 120, "on", "asleep:60"))
        bench = SimpleNamespace(start=lambda name, args: args)
        with patch("test_outputs.FOLLOW_CASES", cases):
            self.assertEqual(start_follow_tests(bench), [(cases[0], [0, 60, "off"]),
                                                         (cases[1], [-1000, 120, "on", "asleep:60"])])

    def test_device_cut_stops_at_last_matching_frame(self):
        minimum = 450 * 48  # 450 ms on the first device
        first, second, third = b"aaaa" * (minimum + 1), b"aaab", b"cccc"
        cut = first[:-4]
        self.assertEqual(device_problems(cut, 1, first), ([], minimum))
        self.assertTrue(device_problems(cut[:-4], 1, first)[0])
        self.assertTrue(device_problems(first, 1, first)[0])
        with patch("test_clock.order_sounds", return_value={1: first, 2: second, 3: third}):
            self.assertEqual(split_devices(cut + second + third), [cut, second, third])

    def test_device_offsets_include_empty_recordings(self):
        self.assertEqual(device_offsets([]), [0])
        self.assertEqual(device_offsets([2, 0, 5]), [0, 8, 8, 28])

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

    # The lines that outputs_test.c prints, with the device's number first in each:
    # OPEN device active milliseconds channels
    # WROTE device first_frame frame_after_the_last active
    # CLOSE device milliseconds
    def test_output_lost_during_second_write(self):
        steps = alsa_steps(["OPEN 1 1 0 2", "WROTE 1 0 480 1", "WROTE 1 480 960 0"])
        steps.expect_active_writes()
        self.assertEqual(steps.problems, ["opened, then active: [True, True, False], not [True, True, True]"])

    def test_playback_through_second_write(self):
        # The second write has two frames. Frame 0 is one too early to be heard with them, and frame 1 is not.
        first = BEFORE_SECOND_WRITE_FRAMES + 1
        last = first + 1
        writes = [f"WROTE 1 0 {first} 1", f"WROTE 1 {first} {last + 1} 1"]
        for frames, whole, passes in (([], False, False), ([0, last], False, False), ([1, last], False, True),
                                      ([1, last], True, False), ([first], False, False), ([first, last], True, True)):
            steps = alsa_steps(writes, frames)
            steps.plays_through_second_write(whole)
            self.assertEqual(not steps.problems, passes, (frames, whole))

    def test_held_write_with_and_without_a_third_device(self):
        lines = ["OPEN 1 1 0 2", "WROTE 1 0 2 1", "CLOSE 1 3000", "OPEN 2 0 0 2"]
        for plays in (False, True):
            third = ["OPEN 3 1 0 2", "WROTE 3 2 4 1"] if plays else []
            frames = [0, 1, 2, 3] if plays else [0, 1]
            steps = alsa_steps(lines + third, frames, [left_behind("alsa"), UNANSWERED])
            write_held_up(steps, plays)
            self.assertEqual(steps.problems, [])

    def test_only_zero_drops_on_the_selected_output_are_allowed(self):
        counts = "sound: alsa output: 2 underruns, 0 frames dropped"
        with patch.object(OutputRun, "taken", return_value=None):
            run = OutputRun("", counts, Path("unused"), 0)
        self.assertEqual(reported(run, "alsa"), [])
        self.assertEqual(reported(run, "pulse"), ["said " + counts])
        run.stderr.append(counts.replace("0 frames", "1 frames"))
        self.assertEqual(reported(run, "alsa"), ["said " + " | ".join(run.stderr)])

    def test_queue_warning_once(self):
        warning = "sound: HALO2_PORT_SOUND_QUEUE_MS=99999 is not a whole number of milliseconds from 40 to 10000, using 10000"
        with patch.object(OutputRun, "taken", return_value=None):
            run = OutputRun("", warning, Path("unused"), 0)
        run.data = numbered(SETTING_FRAMES)
        self.assertEqual(queue_setting(run, "alsa", "99999", 10000)[1], [])
        run.stderr.append(warning)
        self.assertTrue(queue_setting(run, "alsa", "99999", 10000)[1])
        run.stderr[-1] = "sound: alsa output: 1 underruns, 0 frames dropped"
        self.assertEqual(queue_setting(run, "alsa", "99999", 10000)[1], [])

    def test_output_messages_on_failure(self):
        run = SimpleNamespace(stderr=["first", "second"])
        self.assertEqual(messages_unless(run, True), [])
        self.assertEqual(messages_unless(run, False), ["said first | second"])
        run.stderr.clear()
        self.assertEqual(messages_unless(run, False), ["said "])

    def test_off_reports_an_open_output_once(self):
        check = Checks("outputs")
        off = SimpleNamespace(stderr=[], value=lambda key: ["1"], data=b"")
        nowhere = SimpleNamespace(value=lambda key: ["0"], data=b"", stderr=[
            "sound: no output named nowhere, using silence. HALO2_PORT_SOUND_OUTPUT takes auto, pulse or alsa"])
        runs = SimpleNamespace(check=check, run=lambda output, *args: off if output == "off" else nowhere)
        check_silent_outputs(runs)
        self.assertEqual(len(check.results), 2)
        self.assertEqual(check.failed, ["off is silence, and nothing is said of it: an output opened"])

    def test_mixer_replay_rejects_a_bad_wave_header(self):
        bench = SimpleNamespace(start=lambda *args, **kwargs: SimpleNamespace(finish=lambda: None))
        with patch.object(Path, "exists", return_value=True), patch.object(Path, "read_bytes", return_value=bytes(48)):
            with self.assertRaisesRegex(RuntimeError, "no wave file"):
                mixer_through(bench, None, "alsa")

    def test_return_threshold(self):
        self.assertEqual(count_returns([], 0), 0)
        self.assertEqual(count_returns([1000, -100, 10, -11, 0], 1), 2)

    def test_decay_ignores_returns_after_silence(self):
        # Halve the amplitude every 50 ms. A later loud return must not change the fit.
        step = 50 * 48
        heard = [0] * (100 * 48) + [16] * step + [8] * step + [4] * step
        expected = 60 * .05 / (20 * math.log10(2))
        self.assertAlmostEqual(decay_time(heard, 0), expected)
        self.assertEqual(decay_time(heard[:-1], 0), 0)
        self.assertAlmostEqual(decay_time(heard + [0] * step + [16] * step, 0), expected)

    def test_host_away_reports_step_between_frame_numbers(self):
        steps = alsa_steps(["WROTE 1 0 7 1"], [0, 1, 5, 6], [lost_line("alsa"), found_line("alsa")])
        steps.run.calls = ["refused 0", "refused 0"]
        self.assertIn("2 frames played after a step of 4", host_away(steps))
        self.assertEqual(steps.problems, ["2 opens refused, a step of 4 frames, 2 after it"])

    def test_device_loss_uses_the_same_playback_schedule(self):
        cases = auto_waits_runs()
        self.assertCountEqual([comes for *_, comes in cases], ["pulse", "alsa"])
        for kind, count in (("alsa", 3), ("pulse", 2), ("windows", 6)):
            runs = lost_device_runs(kind)
            self.assertEqual(len(runs), count, kind)
            self.assertEqual(len({tuple(sorted(settings.items())) for _, settings, _ in runs}), count, kind)
            cases.extend(runs)
        for arguments, *_ in cases:
            self.assertEqual(tuple(arguments), ("passes", 7 * 48000, "20"))

    def test_device_gap_counts_only_missing_frames(self):
        run = SimpleNamespace(stderr=[lost_line("alsa"), found_line("alsa")], stdout=[], value=lambda key: ["1"],
                              calls=["gone 2"], numbers=lambda: [0, 1, 5, 5],
                              write_problems=lambda: [], write_text=lambda: "")
        _, problems = lost_device(run, "alsa", "write")
        self.assertEqual(problems, ["4 frames taken, gaps [(2, 3), (3, -1)]",
                                    f"the last frame taken is [5], not {RUN_FRAMES - 1}"])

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

    def test_short_dry_spells_can_reach_the_total_limit(self):
        spells = [(HOLD_UPS_TOTAL_US // 10, 0, 0, 0)] * 10
        self.assertEqual(hold_up_problems(spells[:-1]), [])
        self.assertEqual(hold_up_problems(spells), [f"10 dry spells, {HOLD_UPS_TOTAL_US} us in all: {spells[:5]}"])

    def test_write_counts_must_be_complete(self):
        with patch.object(OutputRun, "taken", return_value=None):
            for line in ("", "WRITES", "WRITES 1 10", "WRITES 1 10 0 extra"):
                self.assertEqual(OutputRun(line, "", Path("unused"), 0).write_problems(), ["no WRITES line"])
            self.assertEqual(OutputRun("WRITES 0 0 0", "", Path("unused"), 0).write_problems(), [])

    def test_interpolation_preserves_fractions(self):
        self.assertEqual(interpolated_tone(16 * PHASE_UNIT + PHASE_UNIT // 1024), 0.53466796875)
        self.assertEqual(interpolated_tone(32 * PHASE_UNIT + PHASE_UNIT // 2), 8017)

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
