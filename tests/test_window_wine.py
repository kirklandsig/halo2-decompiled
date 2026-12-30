"""Check the Windows window test runner's output and settings without starting Wine."""

from pathlib import Path
from unittest.mock import Mock

import pytest


@pytest.fixture
def runner(monkeypatch):
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[1] / "port" / "window"))
    import wine_test

    return wine_test


def test_map_checks_keep_their_order(runner):
    text = "PASS map first\r\nNOTE map detail\r\nFAIL map second\r\nPASS room other\r\ndone 1\r\n"
    assert runner.standalone_results(text, "map", "map") == [
        ("PASS", "windows", "map: first"),
        ("FAIL", "windows", "map: second"),
        ("FAIL", "windows", "map: the program ends by itself, every check passed"),
    ]


@pytest.mark.parametrize("end, result", [("done 0\n", "PASS"), ("done 0\r\n", "PASS"), ("done 01", "FAIL"), ("", "FAIL")])
def test_room_case_needs_a_complete_success_line(runner, end, result):
    assert runner.standalone_results("PASS room saved\n" + end, "room", "room campaign") == [
        ("PASS", "windows", "room campaign: saved"),
        (result, "windows", "room campaign: the program ends by itself, every check passed"),
    ]


@pytest.mark.parametrize("mode, own, thread", [
    ("input", False, "0"), ("input", True, None),
    ("held", False, None), ("held-old", False, "0"), ("held-pc", False, "yes"),
    ("close-held", False, None), ("close-held-old", False, "0"), ("close-stuck", False, None),
])
def test_thread_settings(runner, mode, own, thread):
    modes = runner.WineModes(None, None, None, {}, [], None)
    settings = modes.settings(mode, own)
    if thread is None:
        assert "HALO2_PORT_WINDOW_THREAD" not in settings
    else:
        assert settings["HALO2_PORT_WINDOW_THREAD"] == thread
    assert ("PORT_WINDOW_TEST_SETTLE" in settings) == own
    assert modes.env == {}


def test_fullscreen_modes_keep_separate_output(runner, tmp_path, monkeypatch):
    """Check that the full-screen run and its companion use separate output files.

    Each run must start with its files absent, even when a previous
    full-screen run left stale output behind.
    """
    modes = runner.WineModes("wine", tmp_path / "test.exe", tmp_path, {}, [], None)
    given = "fullscreen-display+own"
    for suffix in (".out", ".err", ".status"):
        (tmp_path / (given + suffix)).write_text("stale")
    started = []

    def start(command, **kwargs):
        name = given if not started else "display"
        started.append(name)
        assert command[-1] == runner.windows_path(tmp_path / (name + ".bat"))
        batch = (tmp_path / (name + ".bat")).read_text()
        for suffix in (".out", ".err", ".status"):
            output = tmp_path / (name + suffix)
            assert runner.windows_path(output) in batch and not output.exists()
        (tmp_path / (name + ".out")).write_text("NOTE display hold begins\ndone 0\n")
        (tmp_path / (name + ".status")).write_text("status 0\n")
        return Mock(wait=Mock(return_value=0))

    monkeypatch.setattr(runner.subprocess, "Popen", start)
    monkeypatch.setattr(runner.time, "sleep", lambda seconds: None)
    assert modes.once(given) == "NOTE display hold begins\ndone 0\n"
    assert started == [given, "display"]
    assert [state for state, _, _ in modes.checks] == ["PASS", "PASS"]


# The held mode adds a picture resize to the four common holds.
# Counts appear every 50 frames, so the last line can miss the fifth hold.
@pytest.mark.parametrize("loops, expected", [(3, "FAIL"), (4, "PASS"), (5, "PASS"), (6, "FAIL")])
def test_last_count_can_miss_only_the_final_hold(runner, loops, expected):
    said = ("port window: 50 frames shown (30.0 a second over the last 50)\n"
            "port window: the window's own thread: 2 messages since the last line, 0.1 ms in them; "
            f"held by its title bar, a border or its menu {loops} times so far, 2.0 s, 10 frames shown meanwhile\n")
    result = runner.WineResult("held", "", said, 0, None, [], None)
    assert [state for state, _, _ in runner.wine_held(result)] == [expected, "PASS"]


@pytest.mark.parametrize("status, text", [(None, "none"), (0, "0x0"), (0xC000013A, "0xC000013A")])
def test_close_and_session_report_the_same_status(runner, status, text):
    result = runner.WineResult("close", "", "", status, None, [], None)
    for check in (runner.wine_close, runner.wine_session_end):
        assert check(result)[0][2].endswith(f"(status {text})")


@pytest.mark.parametrize("ready_after, sleeps", [(0, 0), (2, 2), (10, 4)])
def test_polling_stops_at_readiness_or_timeout(runner, monkeypatch, ready_after, sleeps):
    delays = []
    monkeypatch.setattr(runner, "STANDS_STILL", 2)
    monkeypatch.setattr(runner.time, "sleep", delays.append)
    runner.wait_until(lambda: len(delays) >= ready_after, 0.5)
    assert delays == [0.5] * sleeps


def test_fullscreen_exit_before_hold_skips_second_desktop(runner, tmp_path, monkeypatch):
    modes = runner.WineModes("wine", None, tmp_path, {}, [], None)
    mode = "fullscreen-display"
    delays = []
    monkeypatch.setattr(runner.time, "sleep", delays.append)
    (tmp_path / (mode + ".status")).write_text("status 0\n")
    (tmp_path / (mode + ".out")).write_text("done 0\n")
    modes.beside_another(mode, (mode, mode, [], Mock()))
    assert runner.STATUS_SETTLE_SECONDS == 0.2
    assert delays == [runner.STATUS_SETTLE_SECONDS]
    assert [state for state, _, _ in modes.checks] == ["PASS", "FAIL"]
