"""Test how the harness prepares gamepad scripts and decides when to restart a run.

Start with script_delay for delays, script_hold for press lengths, difficulty_taps for menu choices
and second_script_copy for a second script. Start with pad_step_forms for runtime records
and title_frames for the title screen timing that tells the harness when a first press is too early."""

import csv
import json
import math
import os
from unittest.mock import Mock

from winplay import follow_pad, options, pad_notes, pad_scripts, paths, session, title_times
from winplay.tests.support import HERE, capture, check, scratch_folder
from winplay.tests.stage import Stage


def written(folder, name, text):
    """The path of a new file NAME in FOLDER with TEXT in it."""
    path = os.path.join(folder, name)
    with open(path, "w") as f:
        f.write(text)
    return path


def write_follow_source(folder):
    """Write a stand-in gamepad reader that advertises support for following a script."""
    return written(folder, "gamepad_script.c", '/* getenv("%s") */\n' % follow_pad.FOLLOW_SETTING)


def script_copy_path(stage, name):
    """Return the path of the gamepad script copy for the named run."""
    return os.path.join(stage.out, name, "gamepad-script.txt")


def campaign_script(play):
    """Return the timed campaign script's path, parsed steps and line count."""
    path, steps, problems = pad_scripts.timed_script(play, play.find_script("campaign"))
    assert not problems, problems
    with open(path) as f:
        return path, steps, sum(1 for _ in f)


def campaign_run(stage, name, step, *arguments):
    """Run the harness with port/play's campaign script and ARGUMENTS.
    The stand-in reports the script line at index STEP in the parsed steps.
    Return the original steps and the steps in the copy the run reads."""
    play = paths.load_play()
    script, steps, _ = campaign_script(play)
    with open(script) as f:
        before = f.read()
    status, out, err = capture(stage.argv("--no-data", "--script", "campaign", *arguments, "--name", name),
                               stage.env(pad_line=steps[step]["line"]))
    assert status == 0, err + out
    copy = script_copy_path(stage, name)
    assert stage.seen_runs()[-1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
    got, problems = play.read_script(copy)
    assert not problems and len(got) == len(steps), problems
    with open(script) as f:
        assert f.read() == before, "port/play's script was changed"
    return steps, got


def script_copied(text, delay, hold=0.0):
    """The steps of a script after pad_scripts.delayed_script()."""
    with scratch_folder() as d:
        script, copy = written(d, "s.txt", text), os.path.join(d, "t.txt")
        pad_scripts.delayed_script(script, delay, copy, hold)
        got, problems = paths.load_play().read_script(copy)
        assert not problems, problems
        return got


def check_copied_step(original, copy):
    """Check the parts of a script step that must survive a change in timing."""
    for field in ("line", "note", "action", "words"):
        assert copy[field] == original[field], (field, original, copy)


@check
def timed_script_reads():
    """Read each candidate once, keeping only the selected script's steps and errors."""
    play = Mock()
    assert pad_scripts.timed_script(play, None) == (None, [], [])
    play.read_script.assert_not_called()
    with scratch_folder() as folder:
        first = written(folder, "first.txt", "")
        problems = [(1, "bad action")]
        play.read_script.return_value = ([], problems)
        assert pad_scripts.timed_script(play, first) == (first, [], problems)
        play.read_script.assert_called_once_with(first)
        play.read_script.return_value = ([{"wait": "screen"}], problems)
        try:
            pad_scripts.timed_script(play, first)
        except SystemExit as error:
            assert "there is no first-timed.txt" in str(error)
        else:
            raise AssertionError("a script with waits needs a timed copy")
        timed = written(folder, "first-timed.txt", "")
        play.read_script.reset_mock()
        steps = [{"time": 0.5}]
        play.read_script.side_effect = [([{"wait": "screen"}], problems), (steps, [])]
        assert pad_scripts.timed_script(play, first) == (timed, steps, [])
        assert [call.args[0] for call in play.read_script.call_args_list] == [first, timed]


@check
def repeat_limits():
    """Count the round starting exactly at the limit and keep one even when the delay leaves no time."""
    args = options.parser("").parse_args(["--then", "walk", "--then-at", "2", "--then-repeat"])
    args.then_steps = [{"time": 3.0, "action": "release"}]
    for seconds, expected in ((1, 1), (3, 1), (5.9, 1), (6, 2), (10000, pad_scripts.THEN_ROUNDS)):
        args.seconds = seconds
        assert pad_scripts.then_plan(args, None, [], 1)["rounds"] == expected


@check
def script_delay():
    """--script-delay: the run reads a copy of port/play's script with every step later, each line under its own number with
    its comment, and the report's notes still fit; port/play's file is not touched."""
    with Stage() as stage:
        steps, later = campaign_run(stage, "late", 1, "--script-delay", "12.5")
        for step, copy in zip(steps, later):
            check_copied_step(step, copy)
            assert abs(copy["time"] - step["time"] - 12.5) < 1e-6, (step, copy)
        report = stage.report("late")
        assert report["settings"]["script_delay"] == 12.5 and "every step 12.5 s later" in stage.text("late")
        pad = [p for p in report["summary"]["gamepad"] if "line" in p]
        assert pad and pad[0]["note"] == steps[1]["note"], pad
        status, _, err = capture(stage.argv("--no-data", "--script", "title", "--script-delay", "-1"), stage.env())
        assert status != 0 and "--script-delay" in err
    # Only the first timestamp changes. The relative +3 stays the same, so both steps run five seconds later.
    got = script_copied("# a test script\n2 press start-button 1 # first\n+3 press a-button 1 # second\n", 5)
    assert [g["time"] for g in got] == [7.0, 10.0] and got[1]["note"] == "second", got
    return "%d steps, each 12.5 s later" % len(steps)


@check
def script_delay_relative_start():
    """Only the leading + time counts from the read. Later + times keep their spacing."""
    got = script_copied("# opening\n\n+2 press start-button 1 # first\n+3 press a-button 1\n9 release\n", 5)
    assert [step["time"] for step in got] == [7, 10, 14], got
    assert got[0]["line"] == 3 and got[0]["note"] == "first"


@check
def script_hold():
    """--script-hold sets a minimum in seconds for first-script presses without a pad number
    whose hold is in seconds or left out. Longer holds and other steps stay."""
    for line in ("1 pad 2 press a-button 1", "1 press a-button 3r"):
        assert pad_scripts.held_longer(line.split(), 8) == line.split()
    got = script_copied("1 press start-button 3 # a\n5 press a-button # b\n9 press a-button 12 # c\n"
                        "30 down x-button # d\n31 up x-button\n", 0, 8)
    assert [g["time"] for g in got] == [1.0, 5.0, 9.0, 30.0, 31.0], got
    assert [g["words"] for g in got[:4]] == [["start-button", "8"], ["a-button", "8"], ["a-button", "12"], ["x-button"]], got
    assert [g["note"] for g in got[:4]] == ["a", "b", "c", "d"], got
    with Stage() as stage:
        steps, held = campaign_run(stage, "held", 0, "--script-delay", "0", "--script-hold", "7.5")
        assert [h["time"] for h in held] == [s["time"] for s in steps]
        assert all(h["words"][1] == ("7.5" if len(s["words"]) < 2 or float(s["words"][1]) < 7.5 else s["words"][1])
                   for h, s in zip(held, steps) if h["action"] == "press"), held
        assert stage.report("held")["settings"]["script_hold"] == 7.5
        assert "every press held 7.5 s or longer" in stage.text("held")
        assert "first script only, no pad number, numeric or omitted hold" in stage.text("held")
    return "presses held 8 and 7.5 s or longer"


@check
def difficulty_taps():
    """--difficulty: taps of the direction pad that choose the difficulty are added to the run's copy of the script.
    There is one up for easy, one down for heroic, two down for legendary and none for normal.
    They start DIFFICULTY_LEAD seconds before the first absolute time on a line naming the screen in its comment,
    shifted by the delay. They stand after the lines of port/play's campaign script, which all keep their own numbers.
    The settings name the difficulty. When a tap is needed, a script with no such line is refused before Wine runs."""
    with Stage() as stage:
        play = paths.load_play()
        _, steps, _ = campaign_script(play)
        choose = [st for st in steps if pad_scripts.DIFFICULTY_LINE in st["note"]]
        assert len(choose) == 1, "port/play's campaign script has no line naming the difficulty screen"
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "3",
                                              "--difficulty", "easy", "--name", "easy"), stage.env())
        assert status == 0, err + out
        copy = script_copy_path(stage, "easy")
        got, problems = play.read_script(copy)
        assert not problems and len(got) == len(steps) + 1, problems
        for step, copied in zip(steps, got):
            check_copied_step(step, copied)
        tap = got[-1]
        assert tap["action"] == "tap" and tap["words"] == ["dpad-up"] and \
            abs(tap["time"] - (choose[0]["time"] + 3 - pad_scripts.DIFFICULTY_LEAD)) < 1e-6, tap
        assert stage.report("easy")["settings"]["difficulty"] == "easy"
        lines = ["10 press a-button 8  # choose difficulty: A"]
        assert pad_scripts.difficulty_lines(lines, "normal") == []
        heroic = pad_scripts.difficulty_lines(lines, "heroic")
        assert [l.split()[:3] for l in heroic] == [["2", "tap", "dpad-down"]], heroic
        legendary = pad_scripts.difficulty_lines(lines, "legendary")
        assert [l.split()[:3] for l in legendary] == [["2", "tap", "dpad-down"], ["3", "tap", "dpad-down"]], legendary
        status, out, err = capture(stage.argv("--no-data", "--script", "title", "--difficulty", "easy", "--name",
                                              "no-screen"), stage.env())
        assert status != 0 and "--difficulty: no line of the script names the difficulty screen" in err, err
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--name", "plain"), stage.env())
        assert status == 0 and stage.report("plain")["settings"]["difficulty"] == "normal", err + out
    return "3 runs: easy's tap after the script's lines, a script with no such screen refused, normal"


SECOND = "# a test's second script\n0 stick left 0 1 # forward\n+1 press a-button 0.5 # a tap\n\n3 release # the round's end\n"


@check
def second_script_copy():
    """--then's copy: the first script's lines with their numbers and their times moved, then the second one's rounds; a
    comment line is not repeated, nor a press of the second script held longer."""
    play = paths.load_play()
    first, steps, first_lines = campaign_script(play)
    with scratch_folder() as d:
        second, out = written(d, "second.txt", SECOND), os.path.join(d, "copy.txt")
        tsteps, problems = play.read_script(second)
        then = {"path": second, "at": 100.0, "length": 3.0, "rounds": 3}
        pad_scripts.delayed_script(first, 5, out, 8, then)
        got, copy_problems = play.read_script(out)
        with open(out) as f:
            assert f.read().count("a test's second script") == 1, "a comment line repeated in every round"
    assert not problems and pad_scripts.script_end(tsteps) == 3.0, (problems, pad_scripts.script_end(tsteps))
    assert pad_scripts.script_end(steps, 8) == max(s["time"] for s in steps) + 8 and pad_scripts.script_end([]) == 0.0
    assert not copy_problems and then["first_line"] == first_lines + 1, (copy_problems, then)
    head, tail = [g for g in got if g["line"] <= first_lines], [g for g in got if g["line"] > first_lines]
    assert [(g["line"], g["time"] - 5, g["note"]) for g in head] == [(x["line"], x["time"], x["note"]) for x in steps], head
    assert [g["time"] for g in tail] == [105.0, 106.0, 108.0, 108.0, 109.0, 111.0, 111.0, 112.0, 114.0], tail
    assert [g["note"] for g in tail[:3]] == ["forward", "a tap", "the round's end"], tail[:3]
    assert tail[1]["words"] == ["a-button", "0.5"], "a second script's press was held longer"


@check
def second_script_after_difficulty():
    """The saved first line locates the second script after both taps, including when the pad appends it later."""
    play = paths.load_play()
    with Stage() as stage:
        first = written(stage.dir, "first.txt", "10 press a-button # choose difficulty\n")
        second = written(stage.dir, "second.txt", SECOND)
        for pad in ("script", "follow"):
            args = options.parser("").parse_args(stage.argv(
                "--no-data", "--script", first, "--difficulty", "legendary", "--then", second, "--pad", pad,
                "--env", "PORT_ONLINE_PORT_BASE=21000"))
            run = session.Run(args, play, args.library, pad, *options.check(args, play))
            assert run.settings["then"]["first_line"] == 2
            run.make_folders()
            run.fill_folders()
            run.write_settings()
            with open(run.path("settings.json")) as f:
                saved = json.load(f)["then"]
            if pad == "follow":
                with open(run.run_script) as f:
                    assert len(f.readlines()) == 3
                follow_pad.FollowPad(run.run_script, [], [], run.then, SECOND.splitlines()).add_round(20)
            with open(run.run_script) as f:
                lines = f.read().splitlines()
            assert saved["first_line"] == run.then["first_line"] == 4, (pad, saved["first_line"], lines)
            assert lines[saved["first_line"] - 1].startswith("# the second script")


@check
def second_script_options():
    """Check that --then accepts a built-in script by name.
    The harness rejects an unknown name or a script with an invalid command.
    Both --then-repeat and --then-at require --then."""
    play = paths.load_play()
    _, steps, _ = campaign_script(play)
    with Stage() as stage:
        def dry(*arguments):
            return capture(stage.argv("--dry-run", "--no-data", *arguments), stage.env())
        status, o, err = dry("--script", "campaign", "--script-delay", "0", "--then", "walk", "--then-repeat", "--seconds", "400")
        walk, _ = play.read_script(os.path.join(HERE, "scripts", "walk.txt"))
        assert status == 0 and "second script: port/winplay/scripts/walk.txt (%d steps) from script second %g, repeated " \
            "every %g s" % (len(walk), pad_scripts.script_end(steps) + pad_scripts.THEN_GAP, pad_scripts.script_end(walk)) in o, \
            o + err
        broken = written(stage.dir, "broken.txt", "1 press no-such-button\n")
        for arguments, whys in ((("--then", "no-such-script"), ("no second script", "walk")),
                                (("--then", broken), ("broken.txt: line 1",)),
                                (("--then-repeat",), ("need --then",)), (("--then-at", "5"), ("need --then",))):
            status, o, err = dry(*arguments)
            assert status != 0 and all(why in err for why in whys), (arguments, err)
        assert not os.path.exists(stage.seen), "something ran"


@check
def second_script():
    """A run with --then: a second script's steps follow the first's from --then-at plus the script delay.
    With --then-repeat, round starts run up to the time limit or THEN_ROUNDS. The report lists the first round
    and counts the steps in later rounds. The second script's presses are not counted among the menus' presses.
    Without a first script, --then-at defaults to zero."""
    _, steps, first_lines = campaign_script(paths.load_play())
    with Stage() as stage:
        second = written(stage.dir, "second.txt", SECOND)
        # (the stand-in notes every step of the copy it was given)
        status, o, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "0", "--then",
                                            second, "--then-at", "300", "--then-repeat", "--seconds", "310",
                                            "--name", "then"), dict(stage.env("steps"), HALO2_PORT_WINDOWS_SECONDS="1"))
        assert status == 0, err + o
        report, text = stage.report("then"), stage.text("then")
        t = report["settings"]["then"]
        assert t["path"].endswith("second.txt") and [t[k] for k in (
            "at", "length", "rounds", "steps", "first_line", "later_line")] == [300, 3, 4, 3, first_lines + 1, first_lines + 7], t
        copy = script_copy_path(stage, "then")
        assert stage.seen_runs()[-1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        pad = [p for p in report["summary"]["gamepad"] if "line" in p]
        mine = [p["note"] for p in pad if p["line"] > first_lines]
        assert len(mine) == 4 * 4 and mine[:4] == ["forward", "a tap", "a tap", "the round's end"], mine
        assert [p["note"] for p in pad if p["line"] <= first_lines][0] == steps[0]["note"]
        assert "then %s (3 steps) from script second 300, repeated every 3 s, 4 rounds" % t["path"] in text, text
        assert "and 12 steps of the second script's later rounds" in text, text
        assert text.count("the round's end") == 1, "the later rounds' steps are listed"
        assert all(p["line"] <= first_lines for p in report["summary"].get("presses", [])), report["summary"]["presses"]

        status, o, err = capture(stage.argv("--no-data", "--then", second, "--name", "alone"), stage.env("steps"))
        assert status == 0, err + o
        t = stage.report("alone")["settings"]["then"]
        assert t["at"] == 0 and t["rounds"] == 1 and t["first_line"] == 1, t
        got, problems = paths.load_play().read_script(script_copy_path(stage, "alone"))
        assert not problems and [g["time"] for g in got] == [0.0, 1.0, 3.0], got


@check
def second_scripts_kept():
    """The harness's own second scripts read clean, have a header, press no button, name no map and are long enough to
    repeat."""
    play, folder = paths.load_play(), os.path.join(HERE, "scripts")
    names = sorted(n for n in os.listdir(folder) if n.endswith(".txt"))
    assert "walk.txt" in names
    for name in names:
        path = os.path.join(folder, name)
        steps, problems = play.read_script(path)
        assert steps and not problems, (name, problems)
        assert all(x["action"] in ("stick", "release") for x in steps), "%s presses a button" % name
        with open(path) as f:
            body = f.read()
        assert body.startswith("# port/winplay/scripts/%s:" % name) and ".map" not in body, name
        assert pad_scripts.script_end(steps) >= 1, "%s is too short a round to repeat" % name
    return "%d scripts" % len(names)


@check
def pad_step_forms():
    """Check that the harness reads four forms of port/runtime's note of a step.
    They are for a step timed in seconds, in reads, in ticks and in levels. A line that is not a step note is not
    taken for one."""
    head = "port runtime: gamepad script: 12.50 s "
    for extra in ("", ", read 40", ", tick 300 of level 2", ", level 2, its tick 300"):
        m = pad_notes.PAD_STEP_RE.match(head + "(line 7%s): a-button down" % extra)
        assert m and m.group(1) == "12.50" and m.group(2) == "7" and m.group(3) == "a-button down", extra
    for text in (head + "(line x): a-button down", "port runtime: gamepad script: 3.00 s: the script ended (4 steps)",
                 head + "(line 7, read 4: a-button down"):
        assert not pad_notes.PAD_STEP_RE.match(text), text
    lines = [(10.0, head + "(line 7, tick 300 of level 2): a-button down"),
             (11.0, head.replace("12.50", "13.50") + "(line 7, level 2, its tick 300): a-button up")]
    assert pad_notes.presses(lines, 5.0) == [(5.0, 6.0, 7)] and pad_notes.first_down(lines, 5.0) == 5.0
    return "4 forms read, 3 other lines left"


TITLE_START = [(0.25 * i, 6 * i) for i in range(1, 6)]          # a start's frame notes: frames 6 to 30 in 1.25 s
# a busy machine's: a few slow frames, 1 to 2 s apart, then the title screen's pause of seconds
SLOW_START = TITLE_START + [(2.9, 31), (4.7, 32), (10.7, 33), (14.2, 34)]


@check
def title_frames():
    """Check how the harness finds the first title frame from a pause between frames.
    Slow startup frames alone do not count. The pause must begin before the second press.
    If the menus accept that press without a pause, the first pause can come when the level loads."""
    pause = pad_notes.TITLE_PAUSE
    for notes, title in ((TITLE_START + [(4.0, 31), (6.5, 32), (9.0, 33)], (4.0, 31, 1.25)), (SLOW_START, (10.7, 33, 4.7)),
                         (TITLE_START, None), ([(0.5, 1), (3.0, 2), (5.5, 3)], None),       # (in the start's first frames)
                         (TITLE_START + [(4.0, 60)], None),                                 # (many frames across the gap)
                         (TITLE_START + [(1.25 + pause - 0.1, 31)], None),
                         (TITLE_START + [(1.25 + pause, 32)], (1.25 + pause, 32, 1.25))):
        assert pad_notes.title_frame(notes) == title, (notes, pad_notes.title_frame(notes))
    for before, title in ((5.0, (10.7, 33, 4.7)), (4.7, None), (1.0, None)):
        assert pad_notes.title_frame(SLOW_START, before=before) == title, before
    assert pad_notes.second_down([(30.0, 38.0, 16)]) is None and pad_notes.second_down([(30.0, 38.0, 16), (55.0, None, 17)]) == 55.0


@check
def title_delay():
    """The delay --script-delay auto makes of the times measured: whole seconds, the first press at least the chosen
    margin after the latest of them, never before the script's own time. The default margin is TITLE_MARGIN seconds."""
    _, steps, _ = campaign_script(paths.load_play())
    assert title_times.first_press(steps) == min(s["time"] for s in steps) and title_times.first_press([]) is None
    delay, why = title_times.auto_delay(8.0, [11.0, 17.4, 12.3])
    assert delay == 15.0 and "11.0 to 17.4 s in the 3 runs" in why and "begins 5.6 s after that" in why, (delay, why)
    delay, why = title_times.auto_delay(60.0, [20.0])
    assert delay == 0.0 and "begins 40.0 s after that" in why, (delay, why)
    assert title_times.auto_delay(8.0, [11.0], margin=1.0)[0] == 4.0
    assert title_times.auto_delay(8.0, [1.0])[0] == 0.0 and title_times.auto_delay(None, [30.0])[0] == 0.0
    # The gap can overflow even with finite inputs.
    for latest, margin in ((math.nan, 1.0), (math.inf, 1.0), (-math.inf, 1.0), (1e308, 1e308)):
        try:
            title_times.auto_delay(8.0, [latest], margin)
        except ValueError as error:
            assert str(error) == "cannot convert float NaN to integer", error
            continue
        raise AssertionError("accepted a nonfinite title time")
    delay, why = title_times.auto_delay(8.0, [])
    assert delay == math.ceil(title_times.TITLE_FALLBACK + title_times.TITLE_MARGIN - 8.0) and "no title time" in why, (delay, why)


@check
def title_table():
    """The table of measured times: only runs with the same graphics backend and trace setting count, and only the newest."""
    note, read, most = title_times.note_title_time, title_times.read_title_times, title_times.TITLE_SAMPLE
    with scratch_folder() as d:
        table = os.path.join(d, "sub", session.TITLE_TIMES_NAME)
        assert read(table, "vulkan", False) == []
        for i in range(most + 3):
            note(table, "run%d" % i, "msvcrt", "vulkan", False, pad_notes.TitleFrame(10.0 + i, 137, None), 20.5, 12)
        note(table, "soft", "msvcrt", "software", False, pad_notes.TitleFrame(99.0, 137, None), None, 0)
        note(table, "traced", "ucrtbase", "vulkan", True, pad_notes.TitleFrame(77.5, 138, None), 80.0, 0)
        assert read(table, "vulkan", False) == [13.0 + i for i in range(most)], read(table, "vulkan", False)
        assert read(table, "software", False) == [99.0] and read(table, "vulkan", True) == [77.5]
        with open(table) as f:
            rows = [line.rstrip("\n").split("\t") for line in f]
    assert rows[0] == list(title_times.TITLE_TIMES_HEAD) and len(rows) == most + 6 and \
        all(len(r) == len(rows[0]) for r in rows), rows
    return "%d rows" % len(rows)


@check
def menu_press_limits():
    """The menu ends before the second script or at the last original line, even for an empty script."""
    pressed = [(1, 2, 1), (3, 4, 3), (5, 6, 5)]
    assert pad_notes.first_script_presses(pressed, None, None) == pressed
    assert pad_notes.first_script_presses(pressed, None, 0) == []
    assert pad_notes.first_script_presses(pressed, {"first_line": 3}, 5) == pressed[:1]
    assert pad_notes.first_script_presses(pressed, {"first_line": 6}, 3) == pressed[:2]
    assert pad_notes.second_down([]) is None and pad_notes.second_down(pressed) == 3


@check
def presses_noted():
    """Check how the harness pairs button presses with releases and counts frames during each press.
    A button still down at the end has no release time. The harness uses the smallest difference
    between read time and runtime time among nearby notes to estimate the clock offset.
    This limits the effect of late notes as the clocks drift."""
    lines = [(100.0, "port windows: start-up done; calling main")] + [
        (second, "port runtime: gamepad script: " + said) for second, said in (
            (120.5, "20.00 s (line 9): start-button down"), (123.5, "23.00 s (line 9): start-button up"),
            (130.6, "30.00 s (line 10): a-button down"), (131.9, "31.00 s (line 11): left-trigger down 0.50"),
            (133.5, "33.00 s (line 10): a-button up"), (140.7, "40.00 s (line 12): start-button down"))]
    assert pad_notes.first_down(lines, 100.0) == 20.5 and pad_notes.first_down(lines[:1], 100.0) is None and \
        pad_notes.first_down(lines[2:3], 100.0) is None and round(pad_notes.first_down(lines[4:5], 100.0), 3) == 31.9
    steps = pad_notes.timed_steps(lines)
    assert [round(step.second, 3) for step in steps.values()] == [120.5, 123.5, 130.5, 131.5, 133.5, 140.5]
    assert not pad_notes.timed_steps(lines[:1])
    got = pad_notes.presses(lines, 100.0)
    assert got == [(20.5, 23.5, 9), (30.5, 33.5, 10), (31.5, None, 11), (40.5, None, 12)], got
    # A note exactly 300 seconds away counts. One second further, its offset expires.
    boundary = [(t + delay, pad_notes.PAD_LINE + "%d s (line 1): a-button down" % t)
                for t, delay in ((0, 1), (300, 3), (301, 4))]
    assert {k: step.second for k, step in pad_notes.timed_steps(boundary).items()} == {0: 1, 1: 301, 2: 304}
    # two clocks that go apart, 0.1 s in 1,000: a step is counted from the notes near it, whatever a late one says
    began = lambda t: 100.0 + 1.0001 * t
    times = range(0, 3000, 7)
    late = 504
    apart = [(began(t) + (4.0 if t == late else 0.05 * (t % 3)), "port runtime: gamepad script: %.2f s (line 9): "
              "left stick 0.00 1.00" % t) for t in times] + [(3500.0, "another line")]
    estimated = pad_notes.timed_steps(apart)
    assert times.index(late) in estimated and len(estimated) == len(times), len(estimated)
    off = [estimated[k].second - began(t) for k, t in enumerate(times)]
    assert -0.031 <= min(off) and max(off) <= 0.001, (min(off), max(off))
    notes = [(19.0, 136), (21.0, 137), (23.6, 138), (26.0, 139), (34.0, 140)]
    assert len(pad_notes.frames_while_down(notes, 20.5, 23.5)) == 2, "a frame noted just after the release counts"
    assert len(pad_notes.frames_while_down(notes, 30.0, 33.0)) == 0, "no frame while the press was down"


@check
def first_press_and_title():
    """Check which first presses are reported as lost at the title screen, and the reason given.
    The game takes a press as it goes down, at the first frame drawn while it is down. The title screen is ready from
    the frame before its pause. The harness counts frame notes through PRESS_SLACK seconds after release.
    It reports a press as lost if no frame counts or the first one comes before the title screen is ready."""
    title, early = pad_notes.title_frame(SLOW_START), "before the title screen was ready"
    for down, up, lost in ((11.0, 14.0, None), (5.0, 11.0, None), (4.0, 7.0, None),     # (after it; in its pause; just before)
                           (5.0, 8.0, "no frame"),                                      # (over within the pause)
                           (2.0, 12.0, early), (0.9, 2.0, early)):                      # (held across its first frame or not)
        got = pad_notes.first_press_lost(SLOW_START, down, up, title)
        summary = {}
        pad_notes.note_presses(summary, SLOW_START, [(down, up, 1)], title)
        assert summary["presses"][0]["lost"] == summary["title"]["lost"] == got
        assert got is None if lost is None else lost in got, (down, up, got)


def title_run(stage, name, lines, seconds, *arguments, earlier=0.6, **env):
    """A run against the stand-in (title usually at 5 s), with LINES as its script and an earlier run's title time
    in the table: (its report, its text, the starts of the program)."""
    script = written(stage.dir, name + ".txt", lines)
    table = os.path.join(stage.out, title_times.TITLE_TIMES_NAME)
    title_times.note_title_time(table, "earlier", "msvcrt", "vulkan", False, pad_notes.TitleFrame(earlier, 26, None), 2.0, 0)
    argv = stage.argv("--script", script, "--data", stage.data, "--name", name, *arguments)
    argv[argv.index("--seconds") + 1] = str(seconds)
    status, out, err = capture(argv, dict(stage.env("title"), **env))
    assert status == 0, err + out
    return stage.report(name), stage.text(name), [s for s in stage.seen_runs() if s["argv"][0] != "cmd"]


FRAMES = ("--every", "0.5")
EARLY = "0.4 press start-button 6.0   # the title: start, down too early and held\n"


@check
def second_script_no_restart():
    """A press in the second script alone cannot trigger a retry or add a title time."""
    with Stage() as stage:
        second = written(stage.dir, "second.txt", "0 press a-button 0.5\n")
        report, _, runs = title_run(stage, "no-press", "# no menu presses\n", 7,
                                    "--then", second, "--then-at", "2", *FRAMES)
        assert report["summary"]["title"]["first press began"] is None
        with open(os.path.join(stage.out, title_times.TITLE_TIMES_NAME), newline="") as f:
            names = [row["run"] for row in csv.DictReader(f, delimiter="\t")]
        assert names == ["earlier"] and len(runs) == 1, (names, len(runs))


@check
def early_press_started_again():
    """A run whose first press was over before the title screen (no frame drawn while it was down) is stopped and started
    again with the delay its own title time gives; the report counts the frames drawn under each press."""
    with Stage() as stage:
        report, text, runs = title_run(stage, "auto", "# a test script\n1 press start-button 0.5   # the title: start\n",
                                       10, "--title-margin", "1", *FRAMES)
        assert len(runs) == 2, "the run was not started again: %d runs" % len(runs)
        again = report["settings"]["restarts"]
        assert len(again) == 1 and again[0]["script delay"] == 1.0 and again[0]["frame"] == 26, again
        assert 4.5 <= again[0]["title second"] <= 6.5 and again[0]["first press began"] < again[0]["title second"], again
        assert again[0]["why"] == "no frame was drawn while it was down", again
        # the second run: the delay from the first one's own title time
        want = title_times.auto_delay(1.0, [0.6, round(again[0]["title second"], 1)], margin=1.0)[0]
        assert report["settings"]["script_delay"] == want and want >= 4.0, (report["settings"], want)
        copy = script_copy_path(stage, "auto")
        assert runs[1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        later, problems = paths.load_play().read_script(copy)
        assert not problems and later[0]["time"] == 1.0 + want and later[0]["note"] == "the title: start", later
        title = report["summary"]["title"]
        assert title["frame"] == 26 and title["after the title"] > 0, title
        assert "started again: the title screen's first frame (frame 26)" in text and "before it" in text, text
        assert "and no frame was drawn while it was down: the game cannot have taken it" in text, text
        assert "the first press began" in text and "after it" in text and "BEFORE" not in text, text
        assert "the title screen can have taken it" in text and "NOT taken" not in text, text
        assert title["lost"] is None and 0.75 <= title["ready"] <= 1.5, title
        done = report["summary"]["presses"]
        assert len(done) == 1 and done[0]["line"] == 2 and done[0]["frames while down"] >= 1, done
        assert "presses the game cannot have taken (it reads the gamepad once a frame and takes a press as it " \
            "goes down" in text and "title screen was ready): 0 of 1" in text, text
        assert report["summary"]["stop"]["kind"] == "time limit", report["summary"]["stop"]
        assert report["summary"]["data"] == {"files": 1, "unchanged": True}
        for sub in ("root", "live", "work"):
            assert not os.path.exists(os.path.join(stage.out, "auto", sub)), "%s was left" % sub
        # the frames kept are the second run's own
        assert report["frames"] and all(f["second"] <= 10.5 for f in report["frames"]), report["frames"]
        with open(os.path.join(stage.out, title_times.TITLE_TIMES_NAME), newline="") as f:
            rows = list(csv.DictReader(f, delimiter="\t"))
        assert [r["run"] for r in rows] == ["earlier", "auto", "auto"], rows
        assert [r["script delay"] for r in rows[1:]] == ["1", "%g" % want], rows
    return "a run started again once, with its first press %g s later" % want


@check
def early_press_with_a_given_delay():
    """A delay given as a number is run as it is, and the report says that the press came before its screen."""
    with Stage() as stage:
        report, text, runs = title_run(stage, "fixed", "# a test script\n1 press start-button 0.5   # the title: start\n",
                                       7, "--script-delay", "1", *FRAMES)
        assert len(runs) == 1 and report["settings"]["restarts"] == [] and report["settings"]["script_delay"] == 1.0
        assert report["summary"]["title"]["after the title"] < 0 and "BEFORE it" in text, text
        assert report["summary"]["presses"][0]["frames while down"] == 0, report["summary"]["presses"]
        assert "title screen was ready): 1 of 1 (script lines 2)" in text, text
        assert "BEFORE it: NOT taken (no frame was drawn while it was down)" in text, text


@check
def press_held_across_the_title():
    """A press that goes down in the pause before the title screen and is still down at its first frame may reach that
    screen. The run is not started again."""
    with Stage() as stage:
        report, text, runs = title_run(
            stage, "held", "2.2 press start-button 4.0   # the title: start, held across its first frame\n", 8,
            "--title-margin", "1", *FRAMES)
        assert len(runs) == 1 and report["settings"]["restarts"] == [] and report["settings"]["script_delay"] == 0.0, \
            report["settings"]
        title = report["summary"]["title"]
        assert title["after the title"] < 0 and title["lost"] is None, title
        assert report["summary"]["presses"][0]["frames while down"] >= 1, report["summary"]["presses"]
        assert "BEFORE it, and the title screen can have taken it" in text, text


@check
def press_down_too_early():
    """A press that goes down among the start's frames and is held across the title's first one is lost: the game takes a
    press as it goes down. Run with a delay given, the report says so."""
    with Stage() as stage:
        report, text, _ = title_run(stage, "early", EARLY, 8, "--script-delay", "0", *FRAMES)
        assert report["settings"]["restarts"] == [], report["settings"]
        assert "before the title screen was ready" in report["summary"]["title"]["lost"], report["summary"]["title"]
        done = report["summary"]["presses"]
        assert done[0]["frames while down"] >= 2 and done[0]["lost"], done
        assert ", not taken]" in text and "title screen was ready): 1 of 1 (script lines 1)" in text, text
        assert "NOT taken (it went down before the title screen was ready" in text, text
        assert "--script-hold" not in text.split("the longest time between two frames")[1].split("\n")[0], text


@check
def press_down_too_early_started_again():
    """Check that automatic delay restarts a run when the first press begins too early.
    The press begins during startup and stays down through the first title frame."""
    with Stage() as stage:
        report, text, runs = title_run(stage, "early-auto", EARLY, 7, "--title-margin", "0", *FRAMES, earlier=0.1)
        again = report["settings"]["restarts"]
        assert len(runs) == 2 and len(again) == 1 and again[0]["script delay"] == 0.0, again
        assert "before the title screen was ready" in again[0]["why"], again
        assert "it went down before the title screen was ready" in text and report["settings"]["script_delay"] >= 4.0


@check
def pause_after_the_second_press():
    """The harness ignores a pause that begins after the second press goes down. The pause can be a level loading.
    The run is not started again for it."""
    with Stage() as stage:
        report, _, runs = title_run(
            stage, "late-pause", "1 press start-button 0.5 # the title: start\n3 press start-button 0.5 # a menu\n", 11,
            "--title-margin", "0", *FRAMES, earlier=0.1, FAKE_LATE_PAUSE="1")
        assert len(runs) == 1 and report["settings"]["restarts"] == [], "started again"
        assert not report["summary"].get("title", {}).get("frame"), report["summary"].get("title")


@check
def started_again_with_a_followed_script():
    """Both starts request script following and name the same copy."""
    with Stage() as stage:
        source = write_follow_source(stage.dir)
        _, _, runs = title_run(stage, "early-follow", EARLY, 7, "--title-margin", "0", "--pad", "follow", "--script-source",
                               source, *FRAMES, earlier=0.1)
        copy = script_copy_path(stage, "early-follow")
        assert len(runs) == 2 and all(r["env"].get(follow_pad.FOLLOW_SETTING) == "1" and
                                      r["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy for r in runs), \
            [dict((k, v) for k, v in r["env"].items() if k.startswith("HALO2_PORT_GAMEPAD")) for r in runs]


@check
def title_not_timed_without_frames():
    """With no frame asked for nothing times the title screen, and the report says so."""
    with Stage() as stage:
        report, text, _ = title_run(stage, "blind", "1 press start-button 0.5   # the title: start\n", 6)
        assert "the title screen: not timed (the run asked for no frame" in text and "title" not in report["summary"]


@check
def pad_events_in_order():
    """A script's steps in the runtime's order, a press as a down and an up."""
    with scratch_folder() as d:
        script = written(d, "s.txt", "1 press start-button\n1 stick right 0 1\n2 press a-button 3\n"
                                    "2 down left-trigger 0.5\n3 release\n")
        steps = paths.load_play().read_script(script)[0]
        events = pad_scripts.pad_events(steps)
    assert pad_scripts.script_end(steps[:1]) == 1.5 and pad_scripts.script_end(steps[:1], hold=2) == 3
    assert pad_scripts.script_end(steps) == 5 and pad_scripts.script_end(steps, hold=4) == 6
    assert [(second, action, words[:1]) for second, _, _, action, words in events] == [
        (1.0, "down", ["start-button"]), (1.0, "stick", ["right"]), (1.5, "up", ["start-button"]),
        (2.0, "down", ["a-button"]), (2.0, "down", ["left-trigger"]), (3.0, "release", []), (5.0, "up", ["a-button"])], events


@check
def numbered_press_end():
    """The copied line holds for one second even with a longer minimum on plain presses."""
    args = options.parser("").parse_args(["--then", "walk", "--script-hold", "8"])
    args.then_steps = [{"time": 3.0, "action": "release"}]
    with scratch_folder() as folder:
        for pad in ("pad 1 ", "pad 2 ", ""):
            script = written(folder, "one.txt", "0 %spress a-button 1\n" % pad)
            steps, problems = paths.load_play().read_script(script)
            plan = pad_scripts.then_plan(args, script, steps, 0)
            assert not problems and plan["at"] == (11 if pad else 18), plan
