"""Check frame report wording, comparison order and totals without a graphics device."""

from pathlib import Path

import pytest


@pytest.fixture
def reports(monkeypatch, tmp_path):
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[1] / "port" / "graphics"))
    import frame_tests

    monkeypatch.setattr(frame_tests, "OUT", tmp_path)
    return frame_tests


def test_window_mode_names_the_driver_only_in_the_single_run(reports):
    mode = "headless-window"
    assert reports.run_names([mode]) == "the headless device's (the window on)"
    report = []
    test = reports.FrameTest("frame_test.cpp", report, False)
    run = reports.Run(test.stem, mode)
    run.look({"output": "backend headless\n", "status": 0, "done": True, "calls": {}})
    test.frame(run)
    assert "the window on (the library's %s driver)" % reports.WINDOW_DRIVER in report[0]


def test_count_checks_follow_report_order_even_when_a_field_is_missing(reports):
    report = []
    test = reports.FrameTest("draw_test.cpp", report, False)
    run = reports.Run(test.stem, "headless")
    run.look({"output": "stream rows 1 0 0\nvertices four at once 2 8\nscalar steps wide 3\n",
              "status": 0, "done": True, "calls": {}})
    test.frame(run)
    assert test.counts["vertices four at once"]["headless"] == [2, 8]
    assert test.counts["scalar steps wide"]["headless"] is None
    report.clear()
    test.compare()
    assert [line.split(" (")[0] for line in report[:5]] == [
        "vertices four at once", "scalar steps on four lanes at once", "stream reads worked out once a draw",
        "streams read into the vertex stage's rows", "vertex programs as machine code"]
    assert all("FAILS" in line for line in report[:5])


@pytest.mark.parametrize("counts, status, endings", [
    ([(None, None)] * 3, 0, []),
    ([(None, 0), (0, None), (None, None)], 1, ["0 in all FAILS", "0 times in all FAILS"]),
    ([(1, -1), (None, 3), (2, None)], 1, ["3 in all", "3 times in all FAILS"]),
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
