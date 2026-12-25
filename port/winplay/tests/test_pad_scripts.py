"""port/winplay/tests/test_pad_scripts.py: the script a run reads: when it begins, how long its presses are, what comes after
it, and a run begun anew when its first press came too early."""

import os
import shutil

from winplay import follow_pad, pad_notes, pad_scripts, paths, session, title_times
from winplay.tests.support import HERE, capture, check, scratch
from winplay.tests.stage import Stage


@check
def script_delay():
    """--script-delay: the run reads a copy of port/play's script with every step later, each line under its own number with
    its comment, and the report's notes still fit; port/play's file is not touched."""
    with Stage() as stage:
        play = paths.load_play()
        script = pad_scripts.timed_script(play, play.find_script("campaign"))
        with open(script) as f:
            before = f.read()
        steps, _ = play.read_script(script)
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "12.5",
                                              "--name", "late"), stage.env(pad_line=steps[1]["line"]))
        assert status == 0, err + out
        copy = os.path.join(stage.out, "late", "gamepad-script.txt")
        assert stage.seen_runs()[-1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        later, problems = play.read_script(copy)
        assert not problems and len(later) == len(steps), problems
        for a, b in zip(steps, later):
            assert b["line"] == a["line"] and b["note"] == a["note"] and b["action"] == a["action"] and \
                b["words"] == a["words"] and abs(b["time"] - a["time"] - 12.5) < 1e-6, (a, b)
        with open(script) as f:
            assert f.read() == before, "port/play's script was changed"
        report = stage.report("late")
        assert report["settings"]["script_delay"] == 12.5 and "every step 12.5 s later" in stage.text("late")
        pad = [p for p in report["summary"]["gamepad"] if "line" in p]
        assert pad and pad[0]["note"] == steps[1]["note"], pad
        # a script with times counted from the step before: only the first moves
        d = scratch()
        try:
            with open(os.path.join(d, "s.txt"), "w") as f:
                f.write("# a test script\n2 press start-button 1 # first\n+3 press a-button 1 # second\n")
            pad_scripts.delayed_script(os.path.join(d, "s.txt"), 5, os.path.join(d, "t.txt"))
            got, problems = play.read_script(os.path.join(d, "t.txt"))
            assert not problems and [g["time"] for g in got] == [7.0, 10.0] and got[1]["note"] == "second", got
        finally:
            shutil.rmtree(d, ignore_errors=True)
        status, out, err = capture(stage.argv("--no-data", "--script", "title", "--script-delay", "-1"), stage.env())
        assert status != 0 and "--script-delay" in err
        # --script-hold: every press held that long or longer, the times as
        # they were; a press with no hold of its own gets one, a longer hold stays, other steps are left alone
        d = scratch()
        try:
            with open(os.path.join(d, "s.txt"), "w") as f:
                f.write("1 press start-button 3 # a\n5 press a-button # b\n9 press a-button 12 # c\n"
                        "30 down x-button # d\n31 up x-button\n")
            pad_scripts.delayed_script(os.path.join(d, "s.txt"), 0, os.path.join(d, "t.txt"), 8)
            got, problems = play.read_script(os.path.join(d, "t.txt"))
            assert not problems and [g["time"] for g in got] == [1.0, 5.0, 9.0, 30.0, 31.0], got
            assert [g["words"] for g in got[:3]] == [["start-button", "8"], ["a-button", "8"], ["a-button", "12"]], got
            assert got[3]["words"] == ["x-button"] and [g["note"] for g in got[:4]] == ["a", "b", "c", "d"], got
        finally:
            shutil.rmtree(d, ignore_errors=True)
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "0",
                                              "--script-hold", "7.5", "--name", "held"),
                                   stage.env(pad_line=steps[0]["line"]))
        assert status == 0, err + out
        copy = os.path.join(stage.out, "held", "gamepad-script.txt")
        assert stage.seen_runs()[-1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        held, problems = play.read_script(copy)
        assert not problems and [h["time"] for h in held] == [s["time"] for s in steps]
        assert all(h["words"][1] == ("7.5" if len(s["words"]) < 2 or float(s["words"][1]) < 7.5 else s["words"][1])
                   for h, s in zip(held, steps) if h["action"] == "press"), held
        assert stage.report("held")["settings"]["script_hold"] == 7.5
        assert "every press held 7.5 s or longer" in stage.text("held")
        with open(script) as f:
            assert f.read() == before, "port/play's script was changed"
    return "%d steps, each 12.5 s later; presses held 8 and 7.5 s or longer" % len(steps)


@check
def difficulty_taps():
    """--difficulty: the run's copy of port/play's campaign script keeps every line under its own number, with the direction
    pad's taps added after them, DIFFICULTY_LEAD seconds before the press whose comment names the difficulty screen (moved by
    the script's delay): one up for easy, one down for heroic, two for legendary, none for normal; the settings name it; a
    script with no such line is refused before Wine runs."""
    with Stage() as stage:
        play = paths.load_play()
        script = pad_scripts.timed_script(play, play.find_script("campaign"))
        steps, _ = play.read_script(script)
        choose = [st for st in steps if pad_scripts.DIFFICULTY_LINE in st["note"]]
        assert len(choose) == 1, "port/play's campaign script has no line naming the difficulty screen"
        status, out, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "3",
                                              "--difficulty", "easy", "--name", "easy"), stage.env())
        assert status == 0, err + out
        copy = os.path.join(stage.out, "easy", "gamepad-script.txt")
        got, problems = play.read_script(copy)
        assert not problems and len(got) == len(steps) + 1, problems
        for a, b in zip(steps, got):
            assert (a["line"], a["action"], a["words"], a["note"]) == (b["line"], b["action"], b["words"],
                                                                      b["note"]), (a, b)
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


@check
def second_script():
    """--then: a second script's steps follow the first's in the run's copy, from --then-at or a gap after the first script's
    last step, and with --then-repeat round after round to the time limit; the first script's lines keep their numbers; the
    report lists the first round and counts the later ones, and the second script's presses are not counted among the menus'
    presses. The harness's own scripts read clean and press no button."""
    with Stage() as stage:
        play = paths.load_play()
        campaign = pad_scripts.timed_script(play, play.find_script("campaign"))
        steps, _ = play.read_script(campaign)
        with open(campaign) as f:
            first_lines = sum(1 for _ in f)
        d = stage.dir
        second = os.path.join(d, "second.txt")
        with open(second, "w") as f:
            f.write("# a test's second script\n0 stick left 0 1 # forward\n+1 press a-button 0.5 # a tap\n"
                    "\n3 release # the round's end\n")
        tsteps, problems = play.read_script(second)
        assert not problems and pad_scripts.script_end(tsteps) == 3.0, (problems, pad_scripts.script_end(tsteps))
        assert pad_scripts.script_end(steps, 8) == max(s["time"] for s in steps) + 8
        assert pad_scripts.script_end([]) == 0.0
        # the copy: the first script's lines as they were, then the rounds
        then = {"path": second, "at": 100.0, "length": 3.0, "rounds": 3}
        out = os.path.join(d, "copy.txt")
        pad_scripts.delayed_script(campaign, 5, out, 0, then)
        got, problems = play.read_script(out)
        assert not problems and then["first_line"] == first_lines + 1, (problems, then)
        head = [g for g in got if g["line"] <= first_lines]
        assert [(g["line"], g["time"] - 5, g["note"]) for g in head] == [(x["line"], x["time"], x["note"])
                                                                         for x in steps], head
        tail = [g for g in got if g["line"] > first_lines]
        assert [g["time"] for g in tail] == [105.0, 106.0, 108.0, 108.0, 109.0, 111.0, 111.0, 112.0, 114.0], tail
        assert [g["note"] for g in tail[:3]] == ["forward", "a tap", "the round's end"], tail[:3]
        assert tail[1]["words"] == ["a-button", "0.5"], "a second script's press was held longer"
        with open(out) as f:
            assert f.read().count("a test's second script") == 1, "a comment line repeated in every round"
        # by name: the harness's own scripts; a name that is none; options without --then
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--script", "campaign", "--script-delay", "0",
                                            "--then", "walk", "--then-repeat", "--seconds", "400"), stage.env())
        walk, problems = play.read_script(os.path.join(HERE, "scripts", "walk.txt"))
        assert status == 0 and "second script: port/winplay/scripts/walk.txt (%d steps) from script second %g, " \
            "repeated every %g s" % (len(walk), pad_scripts.script_end(steps) + pad_scripts.THEN_GAP, pad_scripts.script_end(walk)) in o, o + err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--then", "no-such-script"), stage.env())
        assert status != 0 and "no second script" in err and "walk" in err, err
        for bad in (["--then-repeat"], ["--then-at", "5"]):
            status, o, err = capture(stage.argv("--dry-run", "--no-data", *bad), stage.env())
            assert status != 0 and "need --then" in err, err
        broken = os.path.join(d, "broken.txt")
        with open(broken, "w") as f:
            f.write("1 press no-such-button\n")
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--then", broken), stage.env())
        assert status != 0 and "broken.txt: line 1" in err, err
        assert not os.path.exists(stage.seen), "something ran"
        # a whole run: the stand-in notes every step of the copy it was given
        status, o, err = capture(stage.argv("--no-data", "--script", "campaign", "--script-delay", "0", "--then",
                                            second, "--then-at", "300", "--then-repeat", "--seconds", "310",
                                            "--name", "then"), dict(stage.env("steps"), HALO2_PORT_WINDOWS_SECONDS="1"))
        assert status == 0, err + o
        report, text = stage.report("then"), stage.text("then")
        t = report["settings"]["then"]
        assert t["at"] == 300 and t["length"] == 3 and t["rounds"] == 4 and t["first_line"] == first_lines + 1 \
            and t["steps"] == 3 and t["path"].endswith("second.txt") and t["later_line"] == first_lines + 7, t
        copy = os.path.join(stage.out, "then", "gamepad-script.txt")
        assert stage.seen_runs()[-1]["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy
        pad = [p for p in report["summary"]["gamepad"] if "line" in p]
        mine = [p for p in pad if p["line"] > first_lines]
        assert len(mine) == 4 * 4 and [p["note"] for p in mine[:4]] == ["forward", "a tap", "a tap",
                                                                        "the round's end"], mine[:4]
        assert [p["note"] for p in pad if p["line"] <= first_lines][0] == steps[0]["note"]
        assert "then %s (3 steps) from script second 300, repeated every 3 s, 4 rounds" % t["path"] in text, text
        assert "and 12 steps of the second script's later rounds" in text, text
        assert text.count("the round's end") == 1, "the later rounds' steps are listed"
        # the menus' presses are the first script's alone
        assert all(p["line"] <= first_lines for p in report["summary"].get("presses", [])), report["summary"]["presses"]
        # a second script with no first one
        status, o, err = capture(stage.argv("--no-data", "--then", second, "--name", "alone"), stage.env("steps"))
        assert status == 0, err + o
        t = stage.report("alone")["settings"]["then"]
        assert t["at"] == 0 and t["rounds"] == 1 and t["first_line"] == 1, t
        got, problems = play.read_script(os.path.join(stage.out, "alone", "gamepad-script.txt"))
        assert not problems and [g["time"] for g in got] == [0.0, 1.0, 3.0], got
        # the harness's own scripts: readable, a header, sticks and releases only, no map named
        names = sorted(n for n in os.listdir(os.path.join(HERE, "scripts")) if n.endswith(".txt"))
        assert "walk.txt" in names
        for n in names:
            path = os.path.join(HERE, "scripts", n)
            own, problems = play.read_script(path)
            assert own and not problems, (n, problems)
            assert all(x["action"] in ("stick", "release") for x in own), "%s presses a button" % n
            with open(path) as f:
                body = f.read()
            assert body.startswith("# port/winplay/scripts/%s:" % n) and ".map" not in body, n
            assert pad_scripts.script_end(own) >= 1, "%s is too short a round to repeat" % n
    return "3 rounds in a copy, 2 runs, %d of the harness's scripts" % len(names)


@check
def pad_step_forms():
    """The runtime's step notes in each form the harness reads ( port/runtime's ): a step timed in seconds, one timed in
    reads, and the two forms of a step timed in the level's ticks; a line that is not a step note is not taken for one."""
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


@check
def title_screen_times():
    """The title screen's time from a run's frame notes, the table of measured times, and the delay --script-delay auto makes
    of them."""
    start = [(0.25 * i, 6 * i) for i in range(1, 6)]            # the start: frames 6 to 30 in 1.25 s
    notes = start + [(4.0, 31), (6.5, 32), (9.0, 33)]
    assert pad_notes.title_frame(notes) == (4.0, 31, 1.25), pad_notes.title_frame(notes)
    assert pad_notes.title_frame(start) is None, "a run with no pause has no title time"
    assert pad_notes.title_frame([(0.5, 1), (3.0, 2), (5.5, 3)]) is None, "a pause in the start's first frames counted"
    assert pad_notes.title_frame(start + [(4.0, 60)]) is None, "many frames across a gap is no pause"
    assert pad_notes.title_frame(start + [(1.25 + pad_notes.TITLE_PAUSE - 0.1, 31)]) is None, "a short gap is no pause"
    assert pad_notes.title_frame(start + [(1.25 + pad_notes.TITLE_PAUSE, 32)]) == (1.25 + pad_notes.TITLE_PAUSE, 32, 1.25)
    # a few slow frames before the pause are not the pause (a busy machine's start: 1 to 2 s apart, then the pause of
    # seconds)
    slow = start + [(2.9, 31), (4.7, 32), (10.7, 33), (14.2, 34)]
    assert pad_notes.title_frame(slow) == (10.7, 33, 4.7), pad_notes.title_frame(slow)
    # a pause that begins after the second press went down is not the title screen's (the menus took that press; its images
    # drew their start with no pause, and the first came in the level's load)
    assert pad_notes.title_frame(slow, before=5.0) == (10.7, 33, 4.7)
    assert pad_notes.title_frame(slow, before=4.7) is None and pad_notes.title_frame(slow, before=1.0) is None
    assert pad_notes.second_down([(30.0, 38.0, 16)]) is None and pad_notes.second_down([(30.0, 38.0, 16), (55.0, None, 17)]) == 55.0
    play = paths.load_play()
    steps, _ = play.read_script(pad_scripts.timed_script(play, play.find_script("campaign")))
    first = title_times.first_press(steps)
    assert first == min(s["time"] for s in steps) and title_times.first_press([]) is None
    # the delay: whole seconds, the first press MARGIN after the latest time measured, never before the script's own time
    delay, why = title_times.auto_delay(8.0, [11.0, 17.4, 12.3])
    assert delay == 15.0 and "11.0 to 17.4 s in the 3 runs" in why, (delay, why)
    assert title_times.auto_delay(8.0, [11.0], margin=1.0)[0] == 4.0
    assert title_times.auto_delay(8.0, [1.0])[0] == 0.0 and title_times.auto_delay(None, [30.0])[0] == 0.0
    delay, why = title_times.auto_delay(8.0, [])
    assert delay == float(-int(-(title_times.TITLE_FALLBACK + title_times.TITLE_MARGIN - 8.0) // 1)) and "no title time" in why
    # the table: only runs with the same graphics backend and trace setting count, and only the newest of them
    d = scratch()
    try:
        table = os.path.join(d, "sub", session.TITLE_TIMES_NAME)
        assert title_times.read_title_times(table, "vulkan", False) == []
        for i in range(title_times.TITLE_SAMPLE + 3):
            title_times.note_title_time(table, "run%d" % i, "msvcrt", "vulkan", False, (10.0 + i, 137), 20.5, 12)
        title_times.note_title_time(table, "soft", "msvcrt", "software", False, (99.0, 137), None, 0)
        title_times.note_title_time(table, "traced", "ucrtbase", "vulkan", True, (77.5, 138), 80.0, 0)
        got = title_times.read_title_times(table, "vulkan", False)
        assert got == [13.0 + i for i in range(title_times.TITLE_SAMPLE)], got
        assert title_times.read_title_times(table, "software", False) == [99.0]
        assert title_times.read_title_times(table, "vulkan", True) == [77.5]
        with open(table) as f:
            rows = f.read().splitlines()
        assert rows[0].split("\t") == list(title_times.TITLE_TIMES_HEAD) and len(rows) == title_times.TITLE_SAMPLE + 6
        assert all(len(r.split("\t")) == len(title_times.TITLE_TIMES_HEAD) for r in rows)
    finally:
        shutil.rmtree(d, ignore_errors=True)
    # the scripted gamepad's first button down among a run's lines
    lines = [(100.0, "port windows: start-up done; calling main"),
             (120.5, "port runtime: gamepad script: 20.00 s (line 9): start-button down"),
             (123.5, "port runtime: gamepad script: 23.00 s (line 9): start-button up")]
    assert pad_notes.first_down(lines, 100.0) == 20.5 and pad_notes.first_down(lines[:1], 100.0) is None
    assert pad_notes.first_down([(5.0, "port runtime: gamepad script: 1.00 s (line 2): left-trigger down 0.50")], 1.0) == 4.0
    assert pad_notes.first_down(lines[2:], 100.0) is None
    # the presses of a run's lines (a button's down with its next up; one still down at the end has no up), and the frames
    # drawn while one was down
    lines += [(130.6, "port runtime: gamepad script: 30.00 s (line 10): a-button down"),
              (131.9, "port runtime: gamepad script: 31.00 s (line 11): left-trigger down 0.50"),
              (133.5, "port runtime: gamepad script: 33.00 s (line 10): a-button up"),
              (140.7, "port runtime: gamepad script: 40.00 s (line 12): start-button down")]
    # each at the runtime's own second, however late its note was read
    #: the soonest read ones give where that clock began
    assert [round(x, 3) for x in pad_notes.pad_seconds(lines).values()] == [120.5, 123.5, 130.5, 131.5, 133.5, 140.5] and \
        not pad_notes.pad_seconds(lines[:1])
    assert pad_notes.presses(lines, 100.0) == [(20.5, 23.5, 9), (30.5, 33.5, 10), (31.5, None, 11), (40.5, None, 12)], \
        pad_notes.presses(lines, 100.0)
    # two clocks that go apart, 0.1 s in 1,000: a step is counted from the notes near it, whatever a late one says
    apart = [(100.0 + 1.0001 * t + (4.0 if t == 500 else 0.05 * (t % 3)), "port runtime: gamepad script: %.2f s (line 9): "
              "left stick 0.00 1.00" % t) for t in range(0, 3000, 7)] + [(3500.0, "another line")]
    off = [got - (100.0 + 1.0001 * t) for t, got in zip(range(0, 3000, 7), pad_notes.pad_seconds(apart).values())]
    assert -0.031 <= min(off) and max(off) <= 0.001, (min(off), max(off))
    notes = [(19.0, 136), (21.0, 137), (23.6, 138), (26.0, 139), (34.0, 140)]
    assert len(pad_notes.frames_while_down(notes, 20.5, 23.5)) == 2, "a frame noted just after the release counts"
    assert len(pad_notes.frames_while_down(notes, 30.0, 33.0)) == 0, "no frame while the press was down"
    # the first press and the title screen: the game takes a press as it goes down, at the first frame drawn while it is
    # down; the title screen is ready from the frame before its pause
    title = pad_notes.title_frame(slow)
    assert pad_notes.first_press_lost(slow, 11.0, 14.0, title) is None, "a press after the title's first frame"
    assert pad_notes.first_press_lost(slow, 5.0, 11.0, title) is None, "a press that went down in the pause"
    assert pad_notes.first_press_lost(slow, 4.0, 7.0, title) is None, "first seen at the frame before the pause"
    assert "no frame" in pad_notes.first_press_lost(slow, 5.0, 8.0, title), "a press over within the pause"
    assert "before the title screen was ready" in pad_notes.first_press_lost(slow, 2.0, 12.0, title), \
        "a press that went down before the title was ready, held across its first frame"
    assert "before the title screen was ready" in pad_notes.first_press_lost(slow, 0.9, 2.0, title)
    return "6 note lists, 4 delays, a table of %d rows, 4 presses, 6 first presses" % (title_times.TITLE_SAMPLE + 5)


def title_run(stage, name, lines, seconds, *options, earlier=0.6, **env):
    """A run against the stand-in whose title screen comes at 5 s, with LINES as its script and an earlier run's title time
    in the table: (its report, its text, the starts of the program)."""
    script = os.path.join(stage.dir, name + ".txt")
    with open(script, "w") as f:
        f.write(lines)
    table = os.path.join(stage.out, title_times.TITLE_TIMES_NAME)
    title_times.note_title_time(table, "earlier", "msvcrt", "vulkan", False, (earlier, 26), 2.0, 0)
    argv = stage.argv("--script", script, "--data", stage.data, "--name", name, *options)
    argv[argv.index("--seconds") + 1] = str(seconds)
    status, out, err = capture(argv, dict(stage.env("title"), **env))
    assert status == 0, err + out
    return stage.report(name), stage.text(name), [s for s in stage.seen_runs() if s["argv"][0] != "cmd"]


FRAMES = ("--every", "0.5")
EARLY = "0.4 press start-button 6.0   # the title: start, down too early and held\n"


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
        copy = os.path.join(stage.out, "auto", "gamepad-script.txt")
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
        # the press of the second run was down while a frame was drawn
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
        with open(os.path.join(stage.out, title_times.TITLE_TIMES_NAME)) as f:
            rows = [r.split("\t") for r in f.read().splitlines()[1:]]
        assert [r[1] for r in rows] == ["earlier", "auto", "auto"] and rows[1][8] == "1" and rows[2][8] == "%g" % want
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
    """A press that goes down in the pause before the title screen and is still down at its first frame is that screen's: the
    run is not started again."""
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
    """With the delay left to the harness such a run is started again."""
    with Stage() as stage:
        report, text, runs = title_run(stage, "early-auto", EARLY, 7, "--title-margin", "0", *FRAMES, earlier=0.1)
        again = report["settings"]["restarts"]
        assert len(runs) == 2 and len(again) == 1 and again[0]["script delay"] == 0.0, again
        assert "before the title screen was ready" in again[0]["why"], again
        assert "it went down before the title screen was ready" in text and report["settings"]["script_delay"] >= 4.0


@check
def pause_after_the_second_press():
    """A pause that begins after the second press went down (the menus took both) is no title screen's, but a level's load:
    the run is not started again for it."""
    with Stage() as stage:
        report, _, runs = title_run(
            stage, "late-pause", "1 press start-button 0.5 # the title: start\n3 press start-button 0.5 # a menu\n", 11,
            "--title-margin", "0", *FRAMES, earlier=0.1, FAKE_LATE_PAUSE="1")
        assert len(runs) == 1 and report["settings"]["restarts"] == [], "started again"
        assert not report["summary"].get("title", {}).get("frame"), report["summary"].get("title")


@check
def started_again_with_a_followed_script():
    """The run started again reads the new copy of a followed script, and still follows it."""
    with Stage() as stage:
        source = os.path.join(stage.dir, "gamepad_script.c")
        with open(source, "w") as f:
            f.write('/* getenv("%s") */\n' % follow_pad.FOLLOW_SETTING)
        _, _, runs = title_run(stage, "early-follow", EARLY, 7, "--title-margin", "0", "--pad", "follow", "--script-source",
                               source, *FRAMES, earlier=0.1)
        copy = os.path.join(stage.out, "early-follow", "gamepad-script.txt")
        assert len(runs) == 2 and all(r["env"].get(follow_pad.FOLLOW_SETTING) == "1" and
                                      r["env"]["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + copy for r in runs), \
            [dict((k, v) for k, v in r["env"].items() if k.startswith("HALO2_PORT_GAMEPAD")) for r in runs]


@check
def title_not_timed_without_frames():
    """With no frame asked for nothing times the title screen, and the report says so."""
    with Stage() as stage:
        report, text, _ = title_run(stage, "blind", "1 press start-button 0.5   # the title: start\n", 6)
        assert "the title screen: not timed (the run asked for no frame" in text and "title" not in report["summary"]
