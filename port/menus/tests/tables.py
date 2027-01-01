"""Check how the runner turns a run into a table of presses, a list of faults and a summary.
Start with runner_table_from_a_stand_in_run for a complete example.
The smaller checks supply reports, screen readings and pictures to test how the runner matches presses
to game reads, judges the results and measures the time to a visible change.

The made-up readings have the runner's form. A row of watch or seen is (second, {window: screen ID},
{window: dialog ID, variant category or setting}). A row of focus is [second, window, screen ID, row, rows].
runner/screens.py has the windows' labels, such as 5.4 for channel 5's shared window.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import time

import suite
from runner import ROOT, SCRIPTS
from runner.commands import FOLLOW_ENV
from runner.pictures_drawn import FrameReader, frame_at, frame_counts, frame_rate, frames_presented
from runner.presses import answer_lines, black_presses, own_pictures, own_times, press_rows
from runner.run_report import (
    RUNTIME_LEVEL_COUNT, RUNTIME_LEVEL_RESTORED, dashboard_ask, level_mark_words, mark_made, reads_of_presses,
    runtime_levels, stop_words)
from runner.saves_folders import saves_at
from runner.screens import state_at
from runner.scripts import read_steps
from runner.table_text import press_lines, table_text
from runner.tables import summary_text, timed_rows, write_table
from runner.windows_program import read_winplay_report, stop_text
from tests.common import PLAY, check, dry_run, read_file, read_json, read_table, run_py, scratch_root, written
from tests.stand_ins import FRAME_WRITER, GAME_C, SCRIPT, STAND_IN, TAP_PLAY, TAP_SCRIPT, build_game


@check
def a_press_with_no_picture_of_its_own_is_counted():
    """The table counts the presses whose kept picture was taken at or after the game's read, or at or after the
    press itself when no read was seen; a press with no picture is not counted.
    An earlier picture counts only toward the total with any picture."""
    def row(at, read, picture):
        return {"line": 1, "run second": at, "step": "a-button down", "note": "", "expected": 6, "as expected": "yes",
                "screen before": "", "screen after": "", "read": None if read is None else {
                    "second": read, "frame": 1, "on": 6, "most": 1, "moves": 1},
                "frame": None if picture is None else {"number": 1, "second": picture, "lit": 1, "pixels": 1,
                                                       "colors": 1, "crc": "0"}}
    rows = [row(10, 10.4, 12.0), row(20, 20.4, 20.2), row(30, None, 31.0), row(40, None, 39.0), row(50, 50.1, None)]
    with_own_frame, with_any_frame = 2, 4
    counts = own_pictures(rows)
    assert counts == [with_own_frame, with_any_frame], counts
    assert own_pictures(rows[-1:]) == [0, 0]
    text = table_text({"name": "p", "settings": {}, "presses": rows}, {})
    assert "pictures: 2 of 4 presses" in text
    assert "at or after the game's read (or the press if no read was seen)" in text
    assert "before the next press or the end of the run" in text
    assert own_pictures([]) == [0, 0] and "pictures:" not in table_text({"name": "p", "settings": {}}, {})


@check
def the_focus_line_distinguishes_no_row_from_no_reading():
    """Show the row in focus and the script's expectation whenever either is known."""
    press = {"line": 1, "run second": 0, "step": "a-button tap", "note": "", "expected": "any", "as expected": "-",
             "screen before": "", "screen after": "", "frame": None}
    for focus, wanted, verdict, words in (
            (None, None, "-", []),
            ([0, None], None, "-", ["focus: no row"]),
            (None, [1, 2], "no row read", ["focus: no row read, expected row 1 of 2: no row read"]),
            ([1, 2], [2, None], "no", ["focus: row 1 of 2, expected row 2 of ?: no"])):
        row = {**press, "row": focus, "expected row": wanted, "row as expected": verdict}
        lines = press_lines(row, {}, False)
        assert [line.strip() for line in lines if "focus:" in line] == words, lines


@check
def both_reports_show_at_most_six_callers():
    """Keep the order of callers and each report's wording when details are missing."""
    callers = [{"text": name} for name in "abcdefg"]
    chain = " (chain: a <- b <- c <- d <- e <- f)"
    assert stop_words({"summary": {"stop": {"signal": 11, "what": "fault", "chain": callers}}}) == (
        "signal 11 at ?: fault" + chain)
    assert stop_text({"kind": "crash", "access": "reading", "stack": callers}) == "a crash at ? (reading)" + chain
    assert stop_text({"kind": "crash", "stack": None}) == "a crash at ?"
    assert stop_text({"kind": "crash", "stack": [{}]}) == "a crash at ? (chain: )"
    assert stop_words({"summary": {"stop": {"signal": 11, "what": "fault", "chain": [{}]}}}) == "signal 11 at ?: fault"
    assert stop_words({"summary": {"stop": {"missing": "f"}}}) == "a missing function, f (), called from ?"
    assert stop_text({"kind": "missing", "missing": "f", "called from": None}) == (
        "a missing function, f (None), called from ?")


@check
def readings_at_a_cutoff_include_the_last_row_at_that_second():
    """A reading at a second is the last row at or before it, also where several rows have that second.
    The readings after a press stop just before the next press or the end of the run.
    Only the last press's count of saves includes the end of the run."""
    counts = [(1, 3), (2, 4), (2, 0), (3, 5)]
    assert saves_at(None, 1) is None and state_at([], 1) is None
    for second, count in ((0, None), (1.5, 3), (2, 0), (4, 5)):
        assert frame_at(counts, second) == saves_at(counts, second) == count
    assert state_at(counts, 2) is counts[2]
    pad = [{"line": n, "run second": n, "what": "a-button down"} for n in (1, 2)]
    report = {"summary": {"gamepad": pad, "reached": {"seconds": 3}}}
    saves = [(1.99, 1), (1.995, 2), (2.99, 3), (3, 4)]
    watch = [(at, {"5.4": number}, {}) for at, number in saves]
    rows = press_rows(report, watch, {}, [], saves=saves)
    assert [(r["top after"], r["saves after"]) for r in rows] == [(1, 1), (3, 4)]


@check
def the_summary_counts_paths_independently_of_the_number_of_faults():
    """One good path and one with two faults give one pass and both explanations in order."""
    good = {"name": "good", "settings": {}, "presses": [], "screens": [], "stop": "still going at the time limit"}
    bad = dict(good, name="bad", settings={"ends": 6}, stop="early")
    assert summary_text([good, bad]).splitlines()[-3:] == [
        "    WRONG: the run did not last to its time limit: early",
        "    WRONG: the run ended on another screen than 0x6: no screen read",
        "1 of 2 paths went as their scripts are written"]
    assert summary_text([]).endswith("0 of 0 paths went as their scripts are written\n")


@check
def the_speed_of_a_run_is_in_the_table():
    """The frames a second from 100 s of a run on, by the harness's looks at the count of frames.
    Here the rate is the same whether it looks ten times a second or once. The test also checks the longest gap
    between observed increases in the count and gets nothing for a run that ends soon after."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        progress = os.path.join(d, "progress.tsv")
        with open(progress, "w") as f:
            f.write("seconds\tframes presented\tclears\n")
            count = 0
            for tenth in range(3000):
                second = tenth / 10.0
                if second >= 90 and tenth % 12 == 0:
                    count += 1
                f.write("%.2f\t%d\t0\n" % (second, count))
        rows = frames_presented(progress)
        assert frame_at(rows, 95.0) == 5, frame_at(rows, 95.0)
        looks = [(tenth / 10.0, tenth * 3 if tenth < 1500 else 4500 + max(0, tenth - 1550) * 3)
                 for tenth in range(1000, 2001)]           # (30 frames a second, and none for five seconds)
        often, seldom = frame_rate([(0.0, 0)] + looks, 100.0), frame_rate(looks[::10], 100.0)
        assert often == {"frames": 2850, "seconds": 100.0, "longest": 5.1}, often
        assert dict(seldom, longest=0) == dict(often, longest=0) and seldom["longest"] == 6.0, seldom
        # (more than one frame between two looks, and a count that begins anew)
        jumps = [(0, 0), (1, 2), (2, 6), (2, 8), (3, 8), (4, 1), (16, 5)]
        assert frame_rate(jumps, 2) == {"frames": 6, "seconds": 14, "longest": 14}, frame_rate(jumps, 2)
        data, text = write_table("x", d, os.path.join(d, "menus"), [], {}, {})
        assert "speed from 100 s on: 0.8 frames a second (166 in 200 s), and 1.2 s at the longest" in text, text
        # The jump just before the advertised start must be left out. The sample at the start counts.
        written(progress, "seconds\tframes presented\n99.99\t0\n100\t400\n110\t410\n")
        data, text = write_table("x", d, os.path.join(d, "menus"), [], {}, {})
        assert "speed from 100 s on: 1.0 frames a second (10 in 10 s)" in text, text
        written(progress, "seconds\tframes presented\n" + "".join("%d\t%d\n" % (100 + i, i) for i in range(9)))
        data, text = write_table("x", d, os.path.join(d, "menus"), [], {}, {})
        assert data["frame rate"] is None and "speed from" not in text, data["frame rate"]


@check
def runner_table_from_a_stand_in_run():
    """A whole pass on a harness that starts no game: its report, with the screens as the runner would have read them,
    gives the table, the summary and the file for a spreadsheet, and the frames it kept are gone."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        script, fake = written(os.path.join(d, "path.txt"), SCRIPT), written(os.path.join(d, "fake_play.py"), STAND_IN)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = run_py(script, "--play", fake, "--out", out, "--menus-out", mout)
        assert p.returncode == 1, p.stdout + p.stderr
        assert not os.path.exists(os.path.join(out, "menus-path", "frames")), "the frames were kept"
        data = read_table(mout, "path")
        # no game ran under the stand-in, so no button count was read
        assert any("no button counts" in w for w in data["wrong"]), data["wrong"]
        assert [r["as expected"] for r in data["presses"]] == ["no screen read"] * 3, data["presses"]
        data["seen"] = [[5, {"5.0": 9}, {}], [20, {"5.0": 6}, {}], [40, {"5.0": 0x13}, {}],
                        [52, {"1.4": 8, "5.0": 0x13}, {"1.4": 0x3b}]]
        written(os.path.join(mout, "path.json"), json.dumps(data))
        p = run_py(script, "--table-only", "--out", out, "--menus-out", mout)
        assert p.returncode == 1, p.stdout + p.stderr
        data = read_table(mout, "path")
        rows = data["presses"]
        assert [r["line"] for r in rows] == [3, 4, 5], rows
        assert [r["as expected"] for r in rows] == ["yes", "yes", "no"], rows
        assert rows[0]["top after"] == 6 and rows[1]["top after"] == 0x13 and rows[2]["top after"] == 8, rows
        assert "c_settings_screen (0x13)" in rows[2]["screen before"], rows[2]
        assert "dialog 0x3b" in rows[2]["screen after"], rows[2]
        assert rows[1]["frame"]["number"] == 150 and rows[1]["frame"]["crc"] == "0badf00d", rows[1]
        assert rows[2]["frame"]["number"] == 170, rows[2]
        assert [o["top"] for o in data["screens"]] == [9, 6, 0x13, 8], data["screens"]
        assert data["stop"].startswith("signal 11 at signin_screen_join_pressed+0x10"), data["stop"]
        assert data["settings"]["seconds"] == 60.0, data["settings"]
        summary = read_file(os.path.join(mout, "summary.txt"))
        assert "path: 2 of 3 presses on the screen named" in summary, summary
        assert "0 of 1 paths went as their scripts are written" in summary, summary
        assert "0x9 > 0x6 > 0x13 > 0x8" in summary, summary
        tsv = read_file(os.path.join(mout, "path.tsv")).splitlines()
        assert len(tsv) == 4 and tsv[3].split("\t")[5] == "no", tsv


@check
def dashboard_reason_in_the_stop():
    """A run whose game asked for the dashboard (port/runtime's port_XLaunchNewImage writes the reason and the page on
    its standard error, which port/play keeps in run.log) has the page and reason in its table's stop; a run log without
    that line, or older than the run, adds nothing."""
    line = ("port runtime: the game asked for the dashboard (reason 3, context 0, parameters 0 0): its network "
            "configuration page; the port has no dashboard, so the program ends through exit with status 0\n")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        run_dir, out = os.path.join(d, "play", "menus-x"), os.path.join(d, "menus")
        os.makedirs(run_dir)
        written(os.path.join(run_dir, "run.log"),
                "# standard error\nport runtime: gamepad script: 1.00 s (line 2): a-button down\n" + line)
        assert dashboard_ask(run_dir) == {"reason": 3, "page": "network configuration"}
        data, text = write_table("x", run_dir, out, [], {}, {}, None, {})
        assert data["stop"].endswith("the game asked for the dashboard's network configuration page (reason 3), "
                                     "which the port does not have, so the program ended with status 0"), data["stop"]
        assert "stopped: no stop recorded; the game asked for the dashboard's network" in text, text
        assert dashboard_ask(run_dir, since=os.path.getmtime(os.path.join(run_dir, "run.log")) + 5) is None
        written(os.path.join(run_dir, "run.log"), "# standard error\n")
        assert dashboard_ask(run_dir) is None


@check
def a_program_without_its_films_is_told_of():
    """On either system the table gives the film player's reason when the log says the game's films are skipped.
    An unrelated film message gives no such line."""
    source = read_file(os.path.join(ROOT, "port", "library", "movie.c"))
    skipped, = re.findall(r'film_report_once\("(the game\'s films are skipped)", why\);', source)
    assert r'"film: %s: %s\n", name, why' in read_file(os.path.join(ROOT, "port", "library", "film_report.h"))
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        for log in ("run.log", "stderr.txt"):
            run_dir, out = os.path.join(d, log, "menus-x"), os.path.join(d, "menus")
            os.makedirs(run_dir)
            for said, line in (("film: %s: the decoder is not there\n" % skipped, "\nfilms: the program showed none: "
                                "the decoder is not there\n"), ("film: another word\n", "")):
                written(os.path.join(run_dir, log), "port windows: start-up done\n" + said)
                _, text = write_table("x", run_dir, out, [], {}, {}, None, {})
                assert line in text and ("films:" in text) == bool(line), (log, text)


@check
def taps_and_a_second_pad_are_tabled():
    """A script's taps and its second gamepad's steps go to port/play as they are written, in the script itself. The
    table names such a step 'BUTTON tap' and 'pad N: ...', and takes a tap's read from the runtime's release of it when
    the runner's own look missed its one frame's count."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_C, ("menus",))
        fake = written(os.path.join(d, "tap_play.py"), TAP_PLAY)
        script = written(os.path.join(d, "path.txt"), TAP_SCRIPT)
        noted = os.path.join(d, "noted.json")
        mout = os.path.join(d, "menus")
        p = run_py(script, "--play", fake, "--out", os.path.join(d, "play"), "--menus-out", mout, "--port-out",
                   os.path.join(d, "port"), "--no-guard", env={"MENUS_TEST_GAME": image, "MENUS_TEST_OUT": noted})
        assert p.returncode == 1, p.stdout + p.stderr
        got = read_json(noted)
        assert FOLLOW_ENV not in got["env"] and os.path.realpath(got["script"]) == os.path.realpath(script), got
        data = read_table(mout, "path")
        assert [(r["line"], r["step"], r["pad"]) for r in data["presses"]] == [
            (2, "start-button down", 1), (3, "dpad-up tap", 1), (5, "dpad-down tap", 1),
            (6, "pad 2: a-button down", 2), (7, "pad 2: dpad-up tap", 2)], data["presses"]
        assert [r["expected"] for r in data["presses"]] == [6, 6, 6, 6, 6], data["presses"]
        # The stand-in counts no button. Each tap's release gives the read time, with one read and one move.
        # The screen comes from a look before the tap was logged.
        taps = [r["read"] for r in data["presses"] if r["step"].endswith(" tap")]
        assert all(t and t["by"] == "runtime" and t["most"] == 1 and t["moves"] == 1 for t in taps), taps
        assert [t["second"] for t in taps] == [2.15, 3.15, 5.15], taps
        assert data["presses"][0]["read"] is None and data["presses"][3]["read"] is None, data["presses"]


@check
def level_mark_by_the_runtime():
    """A game-start script's level mark is the runtime's own: the script goes to port/play whole, and the table gives
    the runtime's level lines and its making of the mark from port/play's report. If a level's end goes unseen,
    a drop to a tick the game could reach between looks counts as a new level."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        script = written(os.path.join(d, "start.txt"),
                         "# a test path for a game start\n# menus: --game-start --cache test-game\n"
                         "1     press start-button 8    # split screen lobby [0xe]: start\n"
                         "level mark                    # [any]: the level begins\n"
                         "+60   tap start-button        # in the game [any]: start\n"
                         "+15   tap b-button            # pause screen [0xc3]: B\n")
        line, = dry_run(script, "--menus-out", os.path.join(d, "menus"))
        assert " --script %s " % script in line and FOLLOW_ENV not in line, line
    level_source = read_file(os.path.join(ROOT, "port", "runtime", "gamepad_script_levels.h"))
    assert RUNTIME_LEVEL_COUNT in level_source
    # port/play's report: the runtime's level lines, its making of the mark
    report = {"summary": {"gamepad": [
        {"what": "start.txt: 6 lines, 4 steps; a gamepad in the first port (at 0.1 s of the run)"},
        {"what": "2.29 s: level 1 began (the game's tick count set up again; its tick 0 when seen, 0 ticks "
                 "counted) (at 2.4 s of the run)"},
        {"line": 3, "what": "start-button down", "run second": 1.1, "script second": 1.0, "note": ""},
        {"what": "527.10 s: level 2 began (the game's tick count back to 0 from 15810 in 0.050 s, no more than the "
                 "game runs in that time: %s; 15810 ticks counted) (at 527.2 s of the run)" %
                 RUNTIME_LEVEL_COUNT},
        {"line": 4, "what": "mark", "run second": 527.2, "script second": 527.1, "note": "", "level": 2, "tick": 0},
        {"line": 5, "what": "start-button tap", "run second": 587.2, "script second": 587.1, "note": ""}]}}
    levels = runtime_levels(report)
    assert levels == [[2.4, 1, "seen"], [527.2, 2, "tick back"]], levels
    mark = mark_made(report)
    assert mark == {"line": 4, "run second": 527.2, "level": 2, "tick": 0}, mark
    assert mark_made({"summary": {"gamepad": report["summary"]["gamepad"][:4]}}) is None
    words = level_mark_words(levels, mark, 2)
    for part in ("on the runtime's own level mark (line 4), made at 527.2 s of the run at level 2's tick 0",
                 "by its tick count gone back, the last level's end not seen"):
        assert part in words, (part, words)
    assert "which was not made (2 steps after it; the runtime's level starts: 2.4 s: level 1)" in \
        level_mark_words(levels[:1], None, 2)
    def text_of(**settings):
        return table_text({"name": "start", "settings": settings, "runtime levels": levels, "mark": mark}, {}, 2)
    text = text_of(**{"level mark": "runtime"})
    assert "steps in the game" not in text_of(), "a script that starts no game has a level mark line"
    assert "the runtime's level starts (run second: level, how it counted it): 2.4: level 1 (the time globals " \
           "seen set up), 527.2: level 2 (its tick count gone back: the last level's end not seen)" in text, text
    assert "steps in the game: on the runtime's own level mark (line 4), made at 527.2 s" in text, text
    first = {**mark, "level": 1, "run second": 2.4}
    assert "the runtime counted that level when it saw the time globals set up" in level_mark_words(levels, first, 2)
    # the game restores the state saved at a level's start as the opening ends: neither of the other two kinds
    assert RUNTIME_LEVEL_RESTORED in level_source
    levels = runtime_levels({"summary": {"gamepad": [
        {"what": "97.40 s: level 2 began (the game's tick count back to 4 from 2210 in 0.050 s, within a level's first 30 "
                 "ticks: %s, the play's start after an opening; 2210 ticks counted) (at 97.5 s of the run)" %
                 RUNTIME_LEVEL_RESTORED}]}})
    text = text_of(**{"level mark": "runtime"})
    assert "97.5: level 2 (its tick count gone back: the state saved at its start restored)" in text and \
        "the runtime counted that level by its tick count gone back to the state saved at its start" in text, text


@check
def windows_level_starts_use_the_nearest_steps_clock():
    """The harness estimates the offset locally because the two clocks can drift."""
    early = {"what": "2.00 s: level 1 began (first)"}
    late = {"what": "905.00 s: level 2 began (next)"}
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        def levels(steps):
            written(os.path.join(d, "report.json"), json.dumps({"summary": {"gamepad": steps}}))
            return runtime_levels(read_winplay_report(d))

        got = levels([early, {"line": 1, "script second": 10, "run second": 10.25},
                      {"line": 2, "script second": 900, "run second": 901.5}, late])
        assert got == [[2.25, 1, "seen"], [906.5, 2, "seen"]], got
        assert levels([early]) == []


@check
def each_picture_is_read_at_most_once():
    """The runner records each picture at most once, only while its note names it (a picture newer than the note is the
    next frame's), and counts its pixels that are not black, whatever the fourth byte of one is."""
    assert frame_counts(b"not a picture") is None
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        # step by step: a picture is recorded once its note names it, not before, and not again
        steps, frame = {"__name__": "steps"}, os.path.join(d, "step.bmp")
        exec(FRAME_WRITER, steps)
        began = time.time()
        reader = FrameReader(frame, began - 1)

        def reads(what, k, late, polled=True):
            """Put frame K's picture or note in place and return the number of frames added.
            Poll twice if POLLED is true."""
            steps[what](frame, k)
            os.utime(frame + (".txt" if what == "note" else ""), (began + k * 0.04 + late,) * 2)
            before = len(reader.frames)
            for _ in range(2 * polled):
                reader.poll(k * 0.04 + late)
            return len(reader.frames) - before
        for k in range(1, 29):
            assert (reads("picture", k, 0.0), reads("note", k, 0.02)) == (0, 1), (k, reader.frames[-2:])
        # a frame that nobody looked at in time: the note still names it, the picture is the next one's
        reads("picture", 29, 0.0, polled=False), reads("note", 29, 0.02, polled=False)
        assert (reads("picture", 30, 0.0), reads("note", 30, 0.02)) == (0, 1), reader.frames[-2:]
        assert [f[:4] for f in reader.frames] == [
            [k * 0.04 + 0.02, k, k * 100, 64 * 48] for k in list(range(1, 29)) + [30]], reader.frames
        # beside a program that writes when it likes: whatever is read is whole and its note's own, and the last is read
        writer = written(os.path.join(d, "writer.py"), FRAME_WRITER)
        frame = os.path.join(d, "frame.bmp")
        reader = FrameReader(frame, time.time() - 1)
        p = subprocess.Popen([sys.executable, writer, frame, "30"])
        started = time.time()
        while p.poll() is None:
            reader.poll(time.time() - started)
            time.sleep(0.005)
        reader.poll(time.time() - started)
        got = reader.frames
        assert all(f[2:] == [f[1] * 100, 64 * 48] for f in got), got
        numbers = [f[1] for f in got]
        assert numbers == sorted(set(numbers)) and numbers[-1] == 30, numbers


@check
def a_levels_fade_in_is_no_black_picture():
    """The runner infers a level start when a screen was up before a press and none is left after it.
    It excuses a black picture then only if the next press has a picture with enough lit pixels."""
    def press(line, before, after, lit):
        return {"line": line, "note": "", "top before": before, "top after": after, "as expected": "yes",
                "frame": None if lit is None else {"lit": lit, "pixels": 307200}}
    lobby, level = press(1, 0xe, None, 0), press(2, None, None, 300000)
    for presses, want in (([lobby, level], []), ([lobby, press(2, None, None, 0)], [1, 2]), ([lobby], [1]),
                          ([lobby, press(2, None, None, None)], [1]), ([press(1, 0xe, 0xe, 0), level], [1]),
                          ([press(1, None, None, 0), level], [1]), ([press(1, 0xe, None, 300000), level], [])):
        got = [r["line"] for r in black_presses(presses)]
        assert got == want, (presses, got, want)
    said = suite.first_wrong({"wrong": ["x"], "presses": [lobby, press(2, None, None, 0)]})
    assert said == "line 1, : left a black picture", said


@check
def two_presses_of_a_button_close_together_keep_their_own_reads():
    """At a short pace three moves of one d-pad button are 0.7 s apart, and on a busy machine the game reads the second 0.3
    s after it came: each press has its own read all the same, and one whose read was missed has none."""
    pad = [{"line": n, "run second": at, "what": "dpad-down tap", "pad": 1} for n, at in (
        (1, 142.0), (2, 142.7), (3, 143.4))]
    reads = [{"button": "dpad-down", "gamepad": 1, "second": at, "most": 1} for at in (141.98, 143.0, 143.47)]
    assert reads_of_presses(pad, reads) == reads
    assert reads_of_presses(pad, reads[:1] + reads[2:]) == [reads[0], None, reads[2]]
    # (with room between them, a read may still seem to come half a second before its press)
    pad = [dict(p, **{"run second": at}) for p, at in zip(pad, (142.4, 146.4, 150.4))]
    reads = [dict(r, second=at) for r, at in zip(reads, (142.0, 146.0, 150.0))]
    assert reads_of_presses(pad, reads) == reads


@check
def a_press_has_the_runtimes_own_time():
    """Check that correcting press times lets the runner judge a tap against the row in focus before the tap.
    Here the harness logs presses 0.1 to 0.35 seconds after their script times. Only the runtime's
    release tells the runner
    that the game reads the last tap. By the time the harness logs it, the row has changed.

    The runner uses at least three steps it makes itself to put the runtime's times on its own clock.
    With fewer steps the times stay unchanged. Late reads by the game do not shift the press times.
    """
    def report():
        pad = []
        for line, at, late, what in ((1, 10.0, 0.1, "dpad-down"), (2, 12.0, 0.3, "dpad-down"),
                                     (3, 14.0, 0.2, "dpad-up"), (4, 16.0, 0.35, "dpad-down")):
            pad.append({"line": line, "script second": at, "run second": at + late, "note": "",
                        "what": what + " tap (down for one read of the game)"})
            pad.append({"line": line, "script second": at + 0.02, "run second": at + late + 0.1, "note": "",
                        "what": what + " up (read by the game)"})
        return {"summary": {"reached": {"seconds": 30.0}, "gamepad": pad}}
    steps = [{"line": n, "note": "main menu [0x6 %d/5]: a move" % row, "action": "tap",
              "words": ["dpad-up" if n == 3 else "dpad-down"], "pad": 1}
             for n, row in ((1, 1), (2, 2), (3, 3), (4, 2))]
    reads = [{"button": b, "gamepad": 0, "second": at, "before": at - 0.01, "most": 1, "top": 6, "up": at + 0.03}
             for b, at in (("dpad-down", 10.03), ("dpad-down", 12.04), ("dpad-up", 14.02))]
    assert [s["words"][0] for s in steps[:3]] == [r["button"] for r in reads]
    focus = [[5.0, "5.4", 6, 1, 5], [10.05, "5.4", 6, 2, 5], [12.06, "5.4", 6, 3, 5], [14.04, "5.4", 6, 2, 5],
             [16.08, "5.4", 6, 3, 5]]
    # (the runtime's seconds are 0.2 behind the runner's here, and it has a step up to 0.05 after it is made)
    made = {1: 10.17, 2: 12.15, 3: 14.2, 4: 16.18}
    # The game reads the first three taps 0.6 s late, and the row moves as late.
    for r in reads:
        r["second"], r["before"], r["up"] = (r[k] + 0.6 for k in ("second", "before", "up"))
    # (the fourth's move comes before the harness notes its tap)
    for f, late in zip(focus[1:], (0.6, 0.6, 0.6, 0.2)):
        f[0] += late
    for seen in (3, 2):
        got = report()
        rows = press_rows(got, [(0.0, {"5.4": 6}, {})], {}, steps, reads[:seen], known=True, focus=focus)
        assert rows[3]["read"]["by"] == "runtime" and rows[3]["row as expected"] == "no", rows[3]
        assert own_times(got, rows, dict(list(made.items())[:seen])) is (seen == 3), seen
        rows = press_rows(got, [(0.0, {"5.4": 6}, {})], {}, steps, reads[:seen], known=True, focus=focus)
        verdicts = [r["row as expected"] for r in rows]
        assert verdicts == ["yes"] * 4 if seen == 3 else verdicts[3] == "no", verdicts


@check
def a_tap_the_poll_missed_is_held_to_the_row_before_it():
    """A tap known by the runtime's release alone, whose move the runner's poll read at the moment it noted the tap: the
    tap is held to the row from before it, not to the one it led to."""
    pad = [{"line": 1, "run second": 65.9, "note": "", "what": "dpad-down tap (down for one read of the game)"},
           {"line": 1, "run second": 65.9, "note": "", "what": "dpad-down up (read by the game)"}]
    report = {"summary": {"reached": {"seconds": 90.0}, "gamepad": pad}}
    focus = [[60.0, "5.4", 0x2F, 3, 7], [63.68, "5.4", 0x2F, 4, 7], [65.9, "5.4", 0x2F, 5, 7]]
    for row, expected in ((4, "yes"), (5, "no")):
        steps = [{"line": 1, "note": "settings [0x2f %d/7]: a move" % row, "action": "tap", "words": ["dpad-down"],
                  "pad": 1}]
        rows = press_rows(report, [(0.0, {"5.4": 0x2F}, {})], {}, steps, [], known=True, focus=focus)
        assert rows[0]["read"]["by"] == "runtime" and rows[0]["row as expected"] == expected, rows[0]
    # The runner knows when it makes the tap more precisely than when the harness logs it.
    # With that time, the runner can credit the tap with a row change before the log entry.
    # It looks back at most half a second, even if the game stands still much longer.
    steps = [{"line": 1, "note": "settings [0x2f 4/7]: a move", "action": "tap", "words": ["dpad-down"], "pad": 1}]
    for moved, made, expected in ((65.88, 65.83, "yes"), (65.88, None, "no"), (65.5, 65.45, "yes"), (65.3, 60.0, "no")):
        focus[-1][0] = moved
        rows = press_rows(report, [(0.0, {"5.4": 0x2F}, {})], {}, steps, [], known=True, focus=focus,
                                made=None if made is None else {1: made})
        assert rows[0]["row as expected"] == expected, (moved, made, rows[0])


@check
def a_press_naming_no_screen_must_still_be_read():
    """A press whose comment names any screen is not judged by the screen, but the game must have read it; with no
    button counts to go by it stays unjudged."""
    report = {"summary": {"reached": {"seconds": 30.0}, "gamepad": [
        {"line": n, "run second": at, "what": "b-button down", "note": "spare [any]: B"} for n, at in (
            (1, 10.0), (2, 20.0))]}}
    watch = [(0.0, {"5.4": 6}, {})]
    reads = [{"button": "b-button", "gamepad": 0, "second": 10.1, "most": 1, "top": 6, "before": 10.08}]
    for known, want in ((True, ["-", "not read"]), (False, ["-", "-"])):
        rows = press_rows(report, watch, {}, [], reads if known else [], known=known)
        assert [r["as expected"] for r in rows] == want, (known, rows)


@check
def a_stopped_runs_presses_have_the_runners_times():
    """The table uses the runner's recorded step times when the guard stops the run and the report is unavailable.
    A move of the runner's own that brought the focus to a step's row is not taken for the step."""
    steps = read_steps(PLAY, os.path.join(SCRIPTS, "settings.txt"))[0][:5]
    lines = [s["line"] for s in steps if s["action"] in ("press", "tap")]
    seconds = dict(zip(lines, (18.0, 25.0, 32.0, 40.5, 42.0)))
    moves = [[39.7, "dpad-up", 3, 1, 5, lines[3]], [40.1, "dpad-up", 2, 1, 5, lines[3]]]
    buttons = ["start-button", "a-button", "start-button", "dpad-up", "dpad-up", "dpad-up", "a-button"]
    reads = [{"second": t + 0.06, "button": b, "gamepad": 0, "most": 1, "top": None, "before": t + 0.05, "up": t + 0.1}
             for t, b in zip((18.0, 25.0, 32.0, 39.7, 40.1, 40.5, 42.0), buttons)]
    focus = [[0.0, "", 9, 1, 1], [18.1, "", 0xa, 1, 2], [25.1, "", 0xa7, 41, 47], [32.1, "", 6, 3, 5],
             [39.77, "", 6, 2, 5], [40.17, "", 6, 1, 5], [40.57, "", 6, 5, 5]]
    watch = [[f[0], {"5.4": f[2]}, {}] for f in focus]
    rows = press_rows({}, watch, {}, steps, reads, focus=focus, made=seconds, moves=moves)
    assert ([r["line"] for r in rows] == lines
            and all(r["as expected"] == r["row as expected"] == "yes" for r in rows)), rows
    assert [r["run second"] for r in rows] == list(seconds.values()) and "(runner's time)" in rows[0]["step"], rows
    # (without the moves the step on the main menu would have the read of one of them, on another row)
    assert press_rows({}, watch, {}, steps, reads, focus=focus, made=seconds)[3]["row as expected"] == "no"


@check
def a_press_is_timed_to_its_first_changed_picture():
    """run.py's answers: from a press to the game's read, to the change of the screens or of the row in focus, and to
    the first picture made after it; the picture that was being made as the change was seen does not count. A press that
    changed nothing, or whose picture never came, has no time."""
    rows = [{"line": n, "run second": at, "note": "n%d" % n, "read": read and {"second": read, "before": read - 0.01}}
            for n, at, read in ((5, 10.0, 10.04), (6, 12.0, 12.03), (7, 14.0, None), (8, 16.0, 16.05), (9, 18.0, 18.1))]
    pictures = [(10.0 + i / 30.0, 100 + i) for i in range(30 * 8)]          # up to 18.0 s
    focus = [(9.0, "5.4", 6, 1, 5), (10.06, "5.4", 6, 2, 5), (18.2, "5.4", 6, 3, 5)]
    watch = [(1.0, {}), (16.55, {})]
    timed_rows(rows, "x", "", {}, {"focus": focus, "seen": watch, "pictures": pictures})
    assert [r["answer"] and r["answer"][:2] for r in rows] == [[10.04, 10.06], None, None, [16.05, 16.55], None], rows
    # (the change at 10.06 is seen beside picture 101, so the first one made after it is 103)
    assert abs(rows[0]["answer"][2] - 10.1) < 0.01 and abs(rows[3]["answer"][2] - 16.6) < 0.01, rows
    lines = answer_lines(rows)
    assert lines[0].startswith("press to picture: 2 presses, median 0.10 s, longest 0.60 s"), lines
    assert "line 8, n8" in lines[1] and "0.50 to the change" in lines[1], lines
    assert answer_lines([dict(r, answer=None) for r in rows]) == []


@check
def rebuilding_a_table_keeps_finished_measurements():
    """The saved settings of the level are the probe results, separate from the run settings."""
    from runner.tables import kept_readings
    rows = [{"said": []}]
    assert kept_readings({"settings in the level": rows}).get("settings") == rows
