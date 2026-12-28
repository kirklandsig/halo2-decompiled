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
    """The full-screen run and its companion each write to files of their own, which are not there yet when each starts:
    those that the full-screen run left behind last time are removed."""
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
