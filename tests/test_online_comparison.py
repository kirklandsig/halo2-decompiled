"""Test the online build scripts and full house comparisons between copies of the game.

Tests for build_test and build_test_windows start at test_windows_native_host_is_private.
Tests for full_house_compare and full_house_compare_test start at
test_objective_reports_first_missing_copy.
"""
from pathlib import Path
from types import SimpleNamespace

import pytest

from port.online import full_house_compare as compare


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


@pytest.fixture
def windows_build(online_path, tmp_path):
    """Make a Windows build with a private log and output folder, leaving the process environment alone."""
    import build_test as build
    import build_test_windows as windows

    test = build.Build.__new__(build.Build)
    test.tree, test.out, test.env, test.log = str(tmp_path), str(tmp_path), {}, []
    test.probe = build.load_probe(Path(build.HERE).parents[1])
    test.args = SimpleNamespace(windows_library="msvcrt")
    return windows.WindowsBuild(test)


def test_build_reports_last_output_after_header_retry(windows_build, monkeypatch, capsys):
    import subprocess

    def completed(status, out="", err=""):
        return subprocess.CompletedProcess([], status, out, err)

    # A failed step shows its output and then its errors as one text, without the blanks around it and with no more than
    # its last 4,000 characters.
    shown_most = 4000
    end_of_output = "x" * (shown_most - len("!"))
    results = iter([completed(0), completed(1, err="'stdio.h' file not found"),
                    completed(2, "discard" + end_of_output, "!\n"), completed(1, err="bad type")])
    calls = []

    def run(cmd, **kwargs):
        calls.append(cmd)
        return next(results)

    monkeypatch.setattr(subprocess, "run", run)
    host = windows_build
    test = host.build
    host.probe = SimpleNamespace(WINDOWS_PORT_CC=["clang"], WINDOWS_HOST_HEADERS="headers")
    assert test.step("empty", ["command"])
    assert not host.compile_host_file("first.c")
    assert not host.compile_host_file("second.c")
    assert ["-Iheaders" in cmd for cmd in calls] == [False, False, True, False]
    assert len(test.log) == 4 and "file not found" in test.log[1]
    assert capsys.readouterr().out.splitlines() == [
        "empty: exit 0", "compile first.c (Windows host, over headers): exit 2", end_of_output + "!",
        "compile second.c (Windows host, the compiler's own headers): exit 1", "bad type"]


@pytest.mark.parametrize("status", [0, 1])
def test_windows_import_library_keeps_export_names(windows_build, tmp_path, monkeypatch, status):
    """Decorate only the library names and keep the DLL names even when dlltool fails."""
    import subprocess

    host = windows_build
    host.dll_dir = tmp_path
    host.tools = {"readobj": "readobj", "dlltool": "dlltool"}
    calls = []

    def run(cmd, **kwargs):
        calls.append(cmd)
        if cmd[0] == "readobj":
            return subprocess.CompletedProcess(cmd, 0, "  Name: Send\n  Name: Other\n  Name: Start\n", "")
        return subprocess.CompletedProcess(cmd, status, "", "failed" if status else "")

    monkeypatch.setattr(subprocess, "run", run)
    assert host.import_library("sample", {}) == (None, set())
    assert not calls
    dll = tmp_path / "sample.dll"
    dll.touch()
    definition = tmp_path / "windows" / "sample.def"
    library = tmp_path / "windows" / "sample.lib"
    path, names = host.import_library("sample", {"Start": 0, "Send": 8})
    assert path == (None if status else str(library))
    assert names == {"Send", "Other", "Start"}
    assert definition.read_text() == "LIBRARY sample.dll\nEXPORTS\nSend@8\nOther\nStart@0\n"
    assert calls == [["readobj", "--coff-exports", str(dll)],
                     ["dlltool", "-m", "i386", "-k", "-d", str(definition), "-l", str(library), "-D", "sample.dll"]]
    assert host.build.log == ["$ " + " ".join(calls[1]) + "\n" + ("failed" if status else "")]


def test_name_rule_labels_clashes_and_lists_all_references(online_path, tmp_path, capsys):
    import build_test as build

    refs = {"host.c": ["__imp__shared@8", "other"]}
    assert not build.name_rule(tmp_path, {"shared"}, refs, "Windows host objects", "windows/host-names.txt")
    assert (tmp_path / "host-names.txt").read_text() == "host.c: __imp__shared@8 other\n"
    assert capsys.readouterr().out.splitlines() == [
        "name rule: the game side defines 1 C names; the Windows host objects refer to 1 of them (windows/host-names.txt)",
        "host.c refers to __imp__shared@8"]


@pytest.fixture
def cases(online_path):
    """Load full house test cases with the online scripts on the import path."""
    from port.online import full_house_compare_test

    return full_house_compare_test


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
    host = {
        compare.NOTE_ON_THE_HILL: [(0, 0b011), (100, 0b110), (200, 0)],
        compare.NOTE_JUGGERNAUTS: [(0, 1), (200, 2)],
        compare.NOTE_HOLDER: [(0, -1), (100, 1)],
        compare.NOTE_TEAM_SCORE: [(0, 4), (200, 0)],
    }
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
    assert compare.OBJECT_VEHICLE == 1
    for name, number in (("host", 1), ("client", 2)):
        # Each row records the clock, object ID, kind, x, y, z and ground flag.
        rows = [f"{at} {number} {compare.OBJECT_VEHICLE} 0 0 0 1\n" for at in range(0, 6001, 500)]
        (tmp_path / (name + "-world")).write_text("".join(rows) + "6000 -1 0 0 0 0 0\n")
    assert not compare.same_world(tmp_path, ["host", "client"])
    missing, extra, summary = capsys.readouterr().out.splitlines()
    assert "vehicle 1" in missing and "not there in 7" in missing
    assert "client has a vehicle 2 in 7 looks" in extra
    assert summary == "  the map's own things: 1 vehicle, 0 moved"


def test_case_failure_counts_once_and_prints_diagnostics(cases, capsys):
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


def test_crate_fall_begins_after_seventy_seconds(cases):
    assert [cases.falls(t) for t in (69000, 70000, 70500, 71000)] == [0, 0, 1.25, 5]


def test_comparison_files_and_unexpected_agreement(cases):
    def compare_files(folder, names):
        assert tuple(names) == cases.COPIES
        assert [(Path(folder) / (name + "-words")).read_text() for name in names] == ["one", "two", ""]
        print("unexpected agreement")
        return True

    assert cases.lists_judged_right("-words", ("one", "two", ""), compare_files, False) == (
        False, "unexpected agreement\n")


def test_objective_and_ride_records_keep_their_own_clocks(cases):
    assert cases.format_objective([(99, 2, 7), (33, 0, 1)]).splitlines() == [
        "33 1 0 1", "99 3 2 7", f"{cases.END} {cases.END // 33} -1 0"]
    key = compare.BOARD_VEHICLE + cases.VEHICLE_SLOT
    assert cases.format_rides([(99, 1), (33, 0)]).splitlines() == [
        "0 0 0 -1", f"99 0 {key} 1", f"33 0 {key} 0", "50000 0 -1 0"]


def test_flag_displacement_starts_and_ends_at_the_third_stop(cases):
    place = (3, 7, 1)
    assert [cases.displace_flag(t, place) for t in (39999, 40000, 59999, 60000)] == [
        place, (5, 7, 1), (5, 7, 1), place]


def test_comparison_report_keeps_masks_and_failure_text(cases):
    def check_files(folder, names):
        assert compare.own_players(folder, names, "") == {"host": 5, "client": 0}
        assert [(Path(folder) / (name + "-hits")).read_text() for name in names] == ["first", ""]
        print("missing hit")
        return False

    assert cases.comparison_report("-hits", ("first", ""), check_files, masks=(5, 0)) == (False, "missing hit\n")


def test_announcement_delays_for_empty_and_matched_lists(tmp_path, capsys):
    names = ["host", "client"]
    for name in names:
        (tmp_path / (name + "-words")).write_text("0 10000\n")
    assert compare.same_words(tmp_path, names)
    assert capsys.readouterr().out == "  0 announcements of 0 kinds: all copies have them\n"

    (tmp_path / "host-words").write_text("2000 1 2\n3000 1 3\n4000 1 4\n5000 1 5\n0 10000\n")
    (tmp_path / "client-words").write_text("2400 1 2\n3100 1 3\n4300 1 4\n5200 1 5\n0 10000\n")
    assert compare.same_words(tmp_path, names)
    assert capsys.readouterr().out.endswith(", 0.30 s later in the middle and 0.40 at most\n")


def test_fight_delays_keep_observation_order_and_missing_events(capsys):
    fights = compare.Fights()
    fights.counts = [40, 10, 30, 20]
    fights.tell("host", "client", False)
    assert "it counts after 30 ms (40 at most), who fired sees it after never" in capsys.readouterr().out
    assert fights.counts == [40, 10, 30, 20]


def test_machine_reports_current_difference_even_when_an_earlier_reading_matches():
    machine = compare.MachineWay([(0, (0.0,)), (1000, (1.0,))], wheel=False)
    turned = []
    assert machine.off((750, (0.25,)), turned) == 0
    assert turned == [0.5]


@pytest.mark.parametrize("drives, limit", [
    (False, compare.JUMP_DISTANCE_ON_FOOT),
    (True, compare.JUMP_DISTANCE_DRIVING),
])
def test_jump_matches_require_both_time_and_distance(drives, limit):
    jump = compare.Jump(3000, 1, 1, (0, 0, 0), drives)

    def matches(clock, distance, step=1):
        other = compare.Jump(clock, 1, step, (distance, 0, 0), drives)
        return compare.really_moved(jump, {"host": ([other], [])}, ["host"])

    assert (compare.JUMP_DISTANCE_ON_FOOT, compare.JUMP_DISTANCE_DRIVING) == (1.5, 6)
    assert compare.SAME_JUMP_MS == 1500
    jump_cutoff = jump.clock - compare.SAME_JUMP_MS
    assert matches(jump_cutoff + 1, limit - 0.1)
    assert not matches(jump_cutoff, 0)
    assert not matches(jump.clock, limit)

    # A zero step marks a move initiated by the test.
    assert (compare.TEST_MOVE_MS, compare.CLOCK_SKEW_MS) == (2000, 200)
    move_start = jump.clock - compare.TEST_MOVE_MS
    move_end = jump.clock + compare.CLOCK_SKEW_MS
    assert matches(move_start + 1, 0, step=0)
    assert not matches(move_start, 0, step=0)
    assert matches(move_end - 1, 0, step=0)
    assert not matches(move_end, 0, step=0)


FIRST_END_MS = compare.MEETING_END_MS - compare.MEETING_END_TOLERANCE_MS
LAST_END_MS = compare.MEETING_END_MS + compare.MEETING_END_TOLERANCE_MS


@pytest.mark.parametrize("elapsed, agrees", [
    (FIRST_END_MS - 1, False),
    (FIRST_END_MS, True),
    (LAST_END_MS, True),
    (LAST_END_MS + 1, False),
])
def test_hit_near_end_of_meeting(elapsed, agrees, capsys):
    assert (FIRST_END_MS, LAST_END_MS) == (3000, 5000)
    host = dict(at=10000, shooter=0, victim=1, hurt=10000 + elapsed, dead=0)
    client = dict(host, hurt=0)
    assert compare.saw_the_same(1, "client", client, "host", host) == agrees
    assert bool(capsys.readouterr().out) == (not agrees)


def test_one_slip_keeps_each_players_largest_step_at_the_time_limit(cases):
    assert cases.TWO_MINUTES_TICKS == 3600 and cases.JUMP_OTHERS == 0
    assert compare.ONE_SLIP_MS == 150
    ticks = cases.TWO_MINUTES_TICKS
    counts = f"0 -1 {ticks} {ticks} 0 0 0 0 0 0\n"
    gap = compare.ONE_SLIP_MS
    jumps = [(0, 0, 0.3), (50, 2, 0.4), (gap, 0, 0.7), (2 * gap + 1, 0, 1.1)]
    client = "".join(f"{clock} {player} {cases.JUMP_OTHERS} {step:.1f} 0 0 0 0 0 0\n"
                     for clock, player, step in jumps)
    good, report = cases.jump_report(counts, client + counts)
    assert good
    assert ("client: others' players jumped on its screen 3 times in 2 minutes of players: "
            "1 of less than 0.5, 1 of 0.5 to 1, 1 of more than 1; the farthest 1.1") in report
