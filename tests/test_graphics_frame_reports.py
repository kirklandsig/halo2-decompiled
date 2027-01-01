"""Check frame reports and window setup in port/graphics/frame_tests.py without a graphics device.

The tests cover report wording, comparison order, totals, note parsing,
saved-frame matching and environment variables for window runs.
"""

from pathlib import Path

import pytest


@pytest.fixture
def reports(monkeypatch, tmp_path):
    port = Path(__file__).resolve().parents[1] / "port"
    monkeypatch.syspath_prepend(str(port))
    monkeypatch.syspath_prepend(str(port / "graphics"))
    import frame_tests
    import watch_tests

    monkeypatch.setattr(watch_tests, "OUT", tmp_path)

    monkeypatch.setattr(frame_tests, "OUT", tmp_path)
    return frame_tests


def test_window_mode_names_the_driver_only_in_the_single_run(reports):
    mode = "headless-window"
    assert reports.run_names([mode]) == "the headless device's (the window on)"
    report = []
    test = reports.FrameTest("frame_test.cpp", report, False)
    run = reports.Run(test.stem, mode)
    run.look({"output": "backend headless\n", "status": 0, "done": True, "checks": {}})
    test.frame(run)
    assert "the window on (the library's %s driver)" % reports.WINDOW_DRIVER in report[0]


def test_count_checks_follow_report_order_even_when_a_field_is_missing(reports):
    report = []
    test = reports.FrameTest("draw_test.cpp", report, False)
    run = reports.Run(test.stem, "headless")
    run.look({"output": "stream rows 1 0 0\nvertices four at once 2 8\nscalar steps wide 3\n",
              "status": 0, "done": True, "checks": {}})
    test.frame(run)
    assert test.counts["vertices four at once"]["headless"] == [2, 8]
    assert test.counts["scalar steps wide"]["headless"] is None
    report.clear()
    test.compare()
    assert [line.split(" (")[0] for line in report[:5]] == [
        "vertices four at once", "scalar steps on four lanes at once", "stream reads worked out once a draw",
        "streams read into the vertex stage's rows", "vertex programs as machine code"]
    assert all("FAILS" in line for line in report[:5])


# Each pair gives (presents without a wait, times a ring part filled up).
# None omits a count from the totals. Zero is a measured count.
# FrameTest.rings records -1 if the required count is missing from the notes.
# A ring count of None means the check never ran.
MISSING_RING_COUNT = -1


@pytest.mark.parametrize("counts, status, endings", [
    ([(None, None)] * 3, 0, []),
    ([(None, 0), (0, None), (None, None)], 1, ["0 in all FAILS", "0 times in all FAILS"]),
    ([(1, MISSING_RING_COUNT), (None, 3), (2, None)], 1, ["3 in all", "3 times in all FAILS"]),
    ([(0, None), (None, 2), (1, 0)], 0, ["1 in all", "2 times in all"]),
])
def test_totals_omit_missing_counts_but_keep_zero_and_errors(reports, monkeypatch, counts, status, endings):
    results = iter(counts)

    def supply_counts(test, exe, log):
        test.given, test.turned = next(results)

    monkeypatch.setattr(reports, "build_test", lambda test, objs, log: test)
    monkeypatch.setattr(reports.FrameTest, "go", supply_counts)
    report = []
    assert reports.run_frame_tests([], [], report) == status
    assert len(report) == len(endings)
    assert all(line.endswith(end) for line, end in zip(report, endings))


def test_frame_line_and_saved_picture(reports):
    run = reports.Run("frame_test", "headless-one-thread")
    pixels = b"\x01\x02\x03\x04"
    # Fixed FNV-1a sums keep the frame lines independent of the reader.
    output = ("frame 4 1 1 00000000\nframe 4 1 1 5734a87d\nframe 4 1 1 abcd\n"
              "frame 4 1 1 00000000 extra\n")
    run.look(dict(output=output, status=0, done=True, checks={"frame": [("PASS", "clear")]}))
    assert not run.holds(4)
    run.picture = (1, 2, pixels)
    assert not run.holds(4)
    run.picture = (1, 1, bytes(4))
    assert not run.holds(4)
    run.picture = (1, 1, pixels)
    assert run.holds(4) and not run.holds(5)
    report = []
    reports.FrameTest("frame_test.cpp", report, False).frame(run)
    assert "size and checksum" in report[0]


def test_frame_and_refused_count_the_same_checks_in_report_order(reports):
    run = reports.Run("draw_test", "headless-one-thread")
    checks = {
        "pixel": [("FAIL", "sample")],
        "draw": [("PASS", "quad")],
        "other": [("PASS", "ignored")],
        "depth": [("FAIL", "clear")],
        "frame": [("PASS", "flip")],
    }
    output = "backend headless\nstderr: graphics: Vulkan backend off\n"
    run.look(dict(output=output, status=0, done=True, checks=checks))
    report = []
    test = reports.FrameTest("draw_test.cpp", report, False)
    test.frame(run)
    assert "2 checks pass" in report[0] and "2 fail" in report[0]
    assert report[1:] == ["  FAIL frame (headless-one-thread): clear", "  FAIL frame (headless-one-thread): sample"]
    test.refused(run)
    assert "FAILS (backend headless, 2 of 4 checks, 1 notes)" in report[-1]


def test_first_matching_note_controls_the_queue_counts(reports):
    run = reports.Run("frame_test", "headless-every")
    good = "copies\t1, 2, 3, 4, 5, 6"
    for bad in ("", "1, 2", "1, -2, 3, 4, 5, 6", "1, 2, 3, 4, 5, x", "1, 2, 3, 4, 5, 6, 7"):
        run.notes = ["copies\t" + bad, good]
        assert run.note("copies", count=6) is None
    run.notes = ["copies\t-1\t1, 2, 3, 4, 5, 6"]
    assert run.note("copies") == [-1]
    assert run.note("copies", count=6) == [1, 2, 3, 4, 5, 6]
    assert run.note("missing", count=6) is None


@pytest.mark.parametrize("shown, wording", [(4, ""), (3, "1 frame behind"), (2, "2 frames behind")])
def test_window_reports_actual_lag(reports, shown, wording):
    run = reports.Run("frame_test", "vulkan-window")
    run.times_file.write_text("header\n" + "time\n" * 4)
    # The window is open (1) at scale 1 with the library loaded (1).
    # The draws made four window calls and left out none.
    output = ("backend vulkan\nwindow 1 %d 640 480 1 1\nwindow answers 4 0\n"
              "stderr: port window 640 x 480 video driver %s\n" % (shown, reports.WINDOW_DRIVER))
    run.look(dict(output=output, status=0, done=True))
    report = []
    test = reports.FrameTest("frame_test.cpp", report, False)
    test.window(run)
    assert not test.failed
    assert wording in report[0] if wording else "behind" not in report[0]


def test_writer_reports_what_matched_when_notes_lag(reports):
    report = []
    test = reports.FrameTest("frame_test.cpp", report, False)
    run = reports.Run(test.stem, reports.EVERY_CHECK_MODE)
    pixels = b"\x10\x20\x30\x40"
    output = "frame 1 1 1 00000000\nframe 2 1 1 cab8f715\nthread stacks 1\n"
    # The queue counts swizzled copies, frames, copies compared, copies that differed,
    # frames compared and frames that differed, in that order.
    run.notes_file.write_text("frame\t2\nsize\t1 x 1\nframe files written\t2\n"
                              "copies of a swizzled target into rows made in the software\t0, 2, 0, 0, 2, 0\n")
    run.look(dict(output=output, done=True, status=0))
    run.picture = (1, 1, pixels)
    test.every_file(run)
    test.newest_file(run)
    run.notes_file.write_text("frame\t1\nsize\t1 x 1\n")
    test.newest_file(run)
    assert not test.failed
    assert all("size and checksum of frame 2" in report[i] for i in (0, 2, 3))
    assert "with notes for frame 1" in report[-1]


@pytest.mark.parametrize("mode", ["headless-window", "vulkan-window"])
def test_window_run_clears_stale_files_and_asks_for_the_wanted_frame(reports, mode, tmp_path, monkeypatch):
    host_settings = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SDL_VIDEO_DRIVER")
    for setting in host_settings + ("SDL_VIDEODRIVER",):
        monkeypatch.setenv(setting, "host")
    runtime = tmp_path / "window-runtime" / ("frame_test-" + mode)
    runtime.mkdir(parents=True)
    (runtime / "stale").touch()
    run = reports.Run("frame_test", mode, number=7)
    assert not any(runtime.iterdir())
    assert run.env["XDG_RUNTIME_DIR"] == str(runtime)
    assert all(setting not in run.env for setting in host_settings)
    assert run.env["SDL_VIDEODRIVER"] == run.env["HALO2_PORT_WINDOW_DRIVER"] == reports.WINDOW_DRIVER
    assert run.env["HALO2_PORT_GAMEPADS"] == "0"
    assert run.env["HALO2_PORT_FRAME_NUMBER"] == "7"
    assert run.env["HALO2_PORT_WINDOW_FRAME_FILE"] == str(run.frame_file)
    assert "HALO2_PORT_FRAME_FILE" not in run.env
