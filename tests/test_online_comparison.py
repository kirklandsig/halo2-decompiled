"""Boundary cases for the online build and full house comparisons."""
from pathlib import Path
from types import SimpleNamespace

import pytest

from port.online import full_house_compare as compare


@pytest.fixture
def online_path(monkeypatch):
    """Make the online build's modules importable as they are when run from port/online."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[1] / "port" / "online"))


def test_windows_native_host_is_private(online_path):
    import build_test as build
    import build_test_windows as windows

    linked = {}

    def link(name, objects, options):
        linked[name] = objects
        return True

    sources = (build.HOST_SOURCES + build.NATIVE_SOURCES +
               (build.SERVER_SOURCE, windows.WINDOWS_TEST_SOURCE, build.CARDS_TEST + ".c"))
    test = SimpleNamespace(built={name: name for name in sources}, host_layer=[], game_side=[], start=[],
                           probe=SimpleNamespace(WINDOWS_ENTRY="entry"), link=link, check_map=lambda name: True)
    good, programs = windows.WindowsBuild.link_all(test)
    assert good
    assert "online_native_test.exe" in programs
    for program in programs:
        objects = linked[program]
        assert all(objects.count(source) == 1 for source in build.PORT_HOST_SOURCES)
        assert objects.count(build.NATIVE_TEST_HOST) == (program == "online_native_test.exe")


def test_objective_reports_first_missing_copy(tmp_path, capsys):
    (tmp_path / "host-objective-2").write_text("4000 0 -1 0\n")
    assert not compare.same_objective(tmp_path, ["host", "client", "client2"], "ball", "-2")
    assert capsys.readouterr().out == "  client wrote nothing about the objective\n"


def test_objective_uses_later_games_leader_and_earliest_end(tmp_path, capsys):
    (tmp_path / "host-leads").touch()
    (tmp_path / "client-leads-2").touch()
    (tmp_path / "host-objective-2").write_text("0 0 0 1\n4000 0 0 2\n9000 0 -1 0\n")
    (tmp_path / "client-objective-2").write_text("0 0 0 1\n4000 0 -1 0\n")
    assert compare.same_objective(tmp_path, ["host", "client"], "ball", "-2")
    assert "1 changes on the leader, client; points: player 0 1" in capsys.readouterr().out


def test_objective_summary_counts_each_hill_player_once():
    host = {compare.NOTE_ON_THE_HILL: [(0, 3), (100, 6), (200, 0)], compare.NOTE_JUGGERNAUTS: [(0, 1), (200, 2)],
            compare.NOTE_HOLDER: [(0, -1), (100, 1)], compare.NOTE_TEAM_SCORE: [(0, 4), (200, 0)]}
    assert compare.objective_summary(host) == [
        "3 players on the hill at one time or another",
        "a territory taken 1 times, by 1 players",
        "1 changes of the juggernaut",
        "points: team 0 4",
    ]


def test_nearest_sample_prefers_later_on_ties():
    rows = [(100,), (300,), (500,)]
    assert compare.nearest_sample_index([], 0, 100) == 0
    assert compare.nearest_sample_index(rows, 0, 199) == 0
    assert compare.nearest_sample_index(rows, 0, 200) == 1
    assert compare.nearest_sample_index(rows, 1, 400) == 2


def test_world_reports_all_failures_before_summary(tmp_path, capsys):
    for name, number in (("host", 1), ("client", 2)):
        rows = ["%d %d 1 0 0 0 1\n" % (at, number) for at in range(0, 6001, 500)]
        (tmp_path / (name + "-world")).write_text("".join(rows) + "6000 -1 0 0 0 0 0\n")
    assert not compare.same_world(tmp_path, ["host", "client"])
    missing, extra, summary = capsys.readouterr().out.splitlines()
    assert "vehicle 1" in missing and "not there in 7" in missing
    assert "client has a vehicle 2 in 7 looks" in extra
    assert summary == "  the map's own things: 1 vehicle, 0 moved"


def test_case_failure_counts_once_and_prints_diagnostics(capsys):
    from port.online import full_house_compare_test as cases

    assert cases.report_case("sample", False, (False, "detail")) == 1
    assert cases.report_case("next", True, (True, "hidden")) == 0
    assert capsys.readouterr().out == "FAILED  sample: found wrong\ndetail\nok      next: agrees\n"


def test_observation_summary_uses_upper_middle_and_truncates_percentile():
    assert compare.observation_summary([9]) == (9, 9, 9)
    assert compare.observation_summary(list(reversed(range(22)))) == (11, 20, 21)


def test_own_players_reads_only_available_mask_bytes(tmp_path):
    import sys

    for length in range(10):
        header = bytes(range(1, length + 1))
        (tmp_path / "host-samples-2").write_bytes(header)
        assert compare.own_players(tmp_path, ["host"], "-2") == {"host": int.from_bytes(header[4:8], sys.byteorder)}


def test_crate_fall_begins_after_seventy_seconds():
    from port.online import full_house_compare_test as cases

    assert [cases.falls(t) for t in (69000, 70000, 70500, 71000)] == [0, 0, 1.25, 5]


def test_build_reports_last_output_after_header_retry(online_path, monkeypatch, tmp_path, capsys):
    import subprocess

    import build_test as build
    import build_test_windows as windows

    def completed(status, out="", err=""):
        return subprocess.CompletedProcess([], status, out, err)

    # A failed step shows its output and then its errors as one text, without the blanks around it and with no more than
    # its last SHOWN_MOST characters.
    shown_most = 4000
    end_of_output = "x" * (shown_most - len("!"))
    results = iter([completed(0), completed(1, err="'stdio.h' file not found"),
                    completed(2, "discard" + end_of_output, "!\n"), completed(1, err="bad type")])
    calls = []

    def run(cmd, **kwargs):
        calls.append(cmd)
        return next(results)

    monkeypatch.setattr(subprocess, "run", run)
    test = build.Build.__new__(build.Build)
    test.tree, test.out, test.env, test.log = str(tmp_path), str(tmp_path), {}, []
    test.probe = SimpleNamespace(WINDOWS_PORT_CC=["clang"], WINDOWS_HOST_HEADERS="headers")
    test.args = SimpleNamespace(windows_library="msvcrt")
    host = windows.WindowsBuild(test)
    assert test.step("empty", ["command"])
    assert not host.compile_host_file("first.c")
    assert not host.compile_host_file("second.c")
    assert ["-Iheaders" in cmd for cmd in calls] == [False, False, True, False]
    assert len(test.log) == 4 and "file not found" in test.log[1]
    assert capsys.readouterr().out.splitlines() == [
        "empty: exit 0", "compile first.c (Windows host, over headers): exit 2", end_of_output + "!",
        "compile second.c (Windows host, the compiler's own headers): exit 1", "bad type"]


def test_name_rule_labels_clashes_and_lists_all_references(online_path, tmp_path, capsys):
    import build_test as build

    refs = {"host.c": ["__imp__shared@8", "other"]}
    assert not build.name_rule(tmp_path, {"shared"}, refs, ("Windows host objects", "windows/host-names.txt"))
    assert (tmp_path / "host-names.txt").read_text() == "host.c: __imp__shared@8 other\n"
    assert capsys.readouterr().out.splitlines() == [
        "name rule: the game side defines 1 C names; the Windows host objects refer to 1 of them (windows/host-names.txt)",
        "host.c refers to __imp__shared@8"]


def test_comparison_files_and_unexpected_agreement():
    from port.online import full_house_compare_test as cases

    def compare_files(folder, names):
        assert tuple(names) == cases.COPIES
        assert [(Path(folder) / (name + "-words")).read_text() for name in names] == ["one", "two", ""]
        print("unexpected agreement")
        return True

    assert cases.lists_judged_right("-words", ("one", "two", ""), compare_files, False) == (
        False, "unexpected agreement\n")


def test_objective_and_ride_records_keep_their_own_clocks():
    from port.online import full_house_compare_test as cases

    assert cases.format_objective([(99, 2, 7), (33, 0, 1)]).splitlines() == [
        "33 1 0 1", "99 3 2 7", f"{cases.END} {cases.END // 33} -1 0"]
    key = compare.BOARD_VEHICLE + cases.VEHICLE_SLOT
    assert cases.format_rides([(99, 1), (33, 0)]).splitlines() == [
        "0 0 0 -1", f"99 0 {key} 1", f"33 0 {key} 0", "50000 0 -1 0"]


def test_flag_displacement_starts_and_ends_at_the_third_stop():
    from port.online import full_house_compare_test as cases

    place = (3, 7, 1)
    assert [cases.displace_flag(t, place) for t in (39999, 40000, 59999, 60000)] == [
        place, (5, 7, 1), (5, 7, 1), place]
