"""Check the menu scripts against docs/writing_a_path.md and the rows available in the game's lists.
Start with scripts_read. The next checks follow the scripts from the title screen through menu choices and presses.
The later checks also use small test scripts and reports to check what the reader and runner accept and report.
"""
import os
import re
import tempfile

from measures.probe import probe_name
from runner import ROOT
from runner.path_faults import path_faults
from runner.presses import press_rows
from runner.ready import PROGRAM_STOPS
from runner.run_report import STILL_GOING, pad_presses, reads_of_presses, report_pad, tap_releases
from runner.screens import GUARD_SCREENS, MAIN_MENU
from runner.script_copies import DEFAULT_HOLD_SECONDS
from runner.scripts import (
    CAMPAIGN, check_script, expected_row, expected_screen, level_offsets, read_steps, script_settings)
from runner.source_numbers import source_in_numbers
import source_tree
from tests.common import PLAY, check, presses, read_source, run_py, scratch_root, scripts, steps_of, written
from tests.script_games import CHOICE_DIALOG, SCREEN_CHANGE_SECONDS, SQUAD_PRIVACY, SQUAD_SETTINGS


@check
def scripts_read():
    for path in scripts():
        steps, problems = check_script(PLAY, path)
        assert not problems, "%s: %s" % (os.path.basename(path), problems)
        assert steps, "%s has no step" % os.path.basename(path)


@check
def scripts_start_with_the_presses_to_the_main_menu():
    """Each script opens with the presses of one of port/play's scripts to the main menu: campaign-timed.txt's, or
    campaign-slow.txt's for a busy machine, the same buttons at the same times, except that the first may come later: a
    first press before the title screen is up is lost, and it must leave a screen change's 25 s
    before the second. A script with saved profiles (--saves) has the first two only: a saved
    profile needs no name; one with a damaged save (--saves-harm) only the first. One that starts on kept saves
    without preferences (--preferences reset) finds the list on its first entry, a new profile, so a move down comes
    where the second press would, and the second press 12 s after it."""
    prefixes = []
    for name in ("campaign-timed.txt", "campaign-slow.txt"):
        steps, problems = PLAY.read_script(os.path.join(ROOT, "port", "play", "scripts", name))
        assert not problems
        prefixes.append([(s["time"], s["words"][0]) for s in presses(steps)][:3])
    for path in scripts():
        own = [(s["time"], s["words"][0]) for s in presses(steps_of(path))][:3]
        second = own[1][0]
        settings, _ = script_settings(path)
        need = 1 if "--saves-harm" in settings else 2 if "--saves" in settings else 3
        if need == 2 and settings.get("--preferences") == ["reset"]:
            assert own[1][1] == "dpad-down" and own[2] == (own[1][0] + 12, "a-button"), "%s: %s" % (path, own)
            own = [own[0], (own[1][0], "a-button")]
        own = own[:need]
        ok = any(len(own) == need and own[1:] == p[1:need] and own[0][1] == p[0][1] and p[0][0] <= own[0][0]
                 <= second - SCREEN_CHANGE_SECONDS for p in prefixes)
        assert ok, "%s does not start with port/play's presses to the main menu: %s" % (os.path.basename(path), own)


# The lists the menus' screens show, by screen: the name the game source makes the list with, the rows it has here, and
# what holds the rows below the room it is made with (None: every place is used). A new profile's colours and emblems
# are picked at random (player_profile_storage.cpp), so no script can name the row those lists open on (RANDOM_ROWS)
LISTS = {MAIN_MENU: ("main menu list", 5, None),
         CHOICE_DIALOG: ("error ok/cancel list", 2, None), 0x13: ("settings list", 2, None),
         SQUAD_SETTINGS: ("squad setting list", 4, "a custom game's four of the ten"),
         SQUAD_PRIVACY: ("squad privacy setting list", 2, "two of three with no online service"),
         0x26: ("player profile edit list", 6, None), 0x27: ("controller settings edit list", 6, None),
         0x28: ("button settings edit list", 4, None), 0x29: ("thumbstick settings edit list", 4, None),
         0x2a: ("look sensitivity settings edit list", 10, None), 0x2b: ("invert look settings edit list", 2, None),
         0x2c: ("auto level settings edit list", 2, None), 0x2d: ("handicap settings edit list", 4, None),
         0x2f: ("multiplayer settings edit list", 7, None), 0x31: ("choose emblem list", 64, None),
         0x32: ("choose player color list", 18, None), 0x34: ("choose model list", 2, None),
         0x36: ("voice mask list", 2, None), 0x37: ("voice through tv list", 4, None),
         0x3a: ("xbox live appear offline list", 2, None), 0xb2: ("variant editing options list", 6, None),
         0xb7: ("vibration settings edit list", 2, None), 0xc2: ("actions list", 3, None),
         0xc8: ("mp controller settings game list", 6, None),
         0xe9: ("choose emblem list", 32, "the second emblem's 32 of 64"), 0xf2: ("subtitle setting list", 3, None),
         0x3c: ("game engine variant category list", 7, "seven of nine"),
         0xcf: ("game engine variant category list", 7, "seven of nine")}
RANDOM_ROWS = (0x31, 0x32, 0xe9)


@check
def rows_named_fit_the_lists():
    """A step's row fits its list. The rows in LISTS fit the room the game source makes for them. Between
    two presses of one pad on one of them the row follows a tap: up or down moves it by one and wraps round the list's
    ends."""
    made = {}
    for file in map(os.path.basename, source_tree.sources()):
        makes_lists = 'user_interface_data_new("' in read_source(file)
        # (the room may have a name; only the files that make lists are read with their numbers written out)
        for name, room in re.findall(r'user_interface_data_new\("([^"]+)", (\w+),',
                                     source_in_numbers(file) if makes_lists else ""):
            made.setdefault(name, set()).add(room)
    for screen, (name, rows, why) in LISTS.items():
        assert name in made and len(made[name]) == 1, (hex(screen), name, made.get(name))
        capacity, = made[name]
        room = int(capacity, 0)
        assert room == rows if why is None else room > rows, (hex(screen), name, room, rows)
    named = 0
    for path in scripts():
        before = {}
        lists = dict(LISTS)
        if CAMPAIGN in script_settings(path)[0]:
            lists[SQUAD_SETTINGS] = (LISTS[SQUAD_SETTINGS][0], 3, "a campaign lobby's three")
        for s in presses(steps_of(path)):
            where = "%s line %d" % (os.path.basename(path), s["line"])
            screen, row = expected_screen(s["note"]), expected_row(s["note"])
            pad, button = s.get("pad", 1), s["words"][0]
            if row:
                named += 1
                assert screen not in RANDOM_ROWS or row[0] is None, "%s names a row picked at random" % where
                assert row[0] is None or row[1] is None or 0 <= row[0] <= row[1], where
                if screen in lists and row[1] is not None:
                    assert row[1] == lists[screen][1], "%s: %s has %d rows, not %d" % (
                        where, lists[screen][0], lists[screen][1], row[1])
                last_screen, last_row, last_button = before.get(pad, (None, None, None))
                if (last_screen == screen and last_row and None not in last_row + row and last_row[1] == row[1]
                        and last_button in ("dpad-up", "dpad-down") and screen in LISTS):
                    move = 1 if last_button == "dpad-down" else -1
                    want = (last_row[0] - 1 + move) % row[1] + 1
                    assert row[0] == want, "%s: %s from row %d of %d leads to row %d, not %d" % (
                        where, last_button, last_row[0], row[1], want, row[0])
            before[pad] = (screen, row, button)
    assert named, "no script names a row"


@check
def only_campaign_scripts_choose_the_campaign():
    """Checks that every script with --campaign names a campaign screen and that all other scripts avoid the campaign.
    The campaign has the focus on the first visit to the main menu, so A or start before a d-pad move selects it."""
    others = []
    for path in scripts():
        campaign = CAMPAIGN in script_settings(path)[0]
        steps = steps_of(path)
        if not campaign:
            others.append((path, presses(steps)))
        met = {expected_screen(s["note"]) for s in steps} & set(GUARD_SCREENS)
        assert bool(met) == campaign, (os.path.basename(path), sorted(met))
    # the focus itself: the menu's five entries wrap, a choice is kept in the current preferences by
    # c_main_menu_list::handle_item and the menu selects it when it shows again (c_main_menu_screen::on_loaded), so
    # after B back from the settings the focus is on the settings, not on the campaign: no A or start may come with the
    # focus on entry 0
    source = read_source("main_menu.cpp")
    again = source[source.index("void c_main_menu_screen::on_loaded()"):]
    again = again[:again.index("\n}")]
    last_item = "global_preferences_globals.current.last_main_menu_item"
    assert f"list.select_item((short){last_item});" in again, again
    assert re.search(r"long index = \*item & k_record_pool_index_mask;\s*" + re.escape(last_item) + " = index;", source)
    rows = LISTS[MAIN_MENU][1]
    chosen = 0
    for path, buttons in others:
        focus = 0
        moved = False  # Distinguish an immediate choice from a return to Campaign in the failure message.
        for s in buttons:
            if expected_screen(s["note"]) != MAIN_MENU:
                continue
            button = s["words"][0]
            if button in ("dpad-up", "dpad-down"):
                focus = (focus + (1 if button == "dpad-down" else -1)) % rows
                moved = True
            elif button in ("a-button", "start-button"):
                if focus == 0:
                    message = ("%s line %d: A with the main menu's focus on the campaign" if moved else
                               "%s line %d chooses the campaign")
                    raise AssertionError(message % (os.path.basename(path), s["line"]))
                chosen += 1
    # Count choices across all scripts. One script may make several.
    no_choice = ("profile-pick.txt", "saves-damaged.txt")
    assert chosen >= len(others) - len(no_choice), chosen


@check
def scripts_tap_the_dpad():
    """Every d-pad move is a tap (down for exactly one of the game's reads, so one move at any frame rate): no script
    holds a d-pad button (press or down). Taps count seconds from the script's start or, after the level mark, from the
    level's start. The next press comes at least 4 s after a tap except for A after a move. Before the mark a tap of A
    comes only right after a d-pad tap, under 4 s after it. The runtime waits for the scheduled time and for the game
    to read the move's release. The game reads A at least two reads after the move
    (join-guest.txt, on a list whose entries come and go)."""
    check_taps(scripts())
    # a tap needs one button that the game names
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = written(os.path.join(d, "taps.txt"),
                    "# taps\n60 press start-button 8 # title [0x9]: start\n90 tap dpad-up # main menu [0x6]: up\n"
                    "+5 tap dpad-up # main menu [0x6]: up\n100r tap dpad-up # main menu [0x6]: up\n"
                    "120 tap # main menu [0x6]: up\n130 tap dpad-sideways # main menu [0x6]: up\n")
        steps, problems = read_steps(PLAY, p)
        assert [s["line"] for s in steps] == [2, 3, 4, 5], steps
        assert steps[1]["action"] == "tap" and steps[1]["time"] == 90.0 and steps[1]["words"] == ["dpad-up"], steps
        assert [line for line, _ in problems] == [6, 7], problems


def check_taps(paths):
    for path in paths:
        steps = steps_of(path)
        for s in steps:
            if s["action"] in ("press", "down") and s["words"][0].startswith("dpad-"):
                raise AssertionError("%s line %d holds the d-pad" % (os.path.basename(path), s["line"]))
        # Menu times count from the start of the script. Game times count from the start of the level.
        # Add a million seconds to put the game presses well past the menu presses for the spacing checks.
        # This leaves the time between game presses unchanged.
        offsets, _ = level_offsets(path)
        ps = [dict(s, time=offsets[s["line"]] + 1e6) if s["time"] is None and s["line"] in offsets else s
              for s in presses(steps)]
        assert all(s["time"] is not None for s in ps), "%s: a press with no time" % os.path.basename(path)
        assert any(s["action"] == "tap" for s in ps), "%s has no tap" % os.path.basename(path)
        for i, (a, b) in enumerate(zip(ps, ps[1:] + [None])):
            if a["action"] != "tap":
                continue
            if a["line"] in offsets:
                # in the game every press is a tap (one read: one press at any frame rate), 4 s apart but for an A right
                # after a move
                if b is None or b["words"][0] == "a-button" and a["words"][0].startswith("dpad-"):
                    continue
                assert b["time"] - a["time"] >= 4, "%s line %d" % (os.path.basename(path), b["line"])
                continue
            if a["words"][0] == "a-button":
                before = ps[i - 1] if i else None
                assert before is not None and before["action"] == "tap" and before["words"][0].startswith(
                    "dpad-") and a["time"] - before["time"] < 4, "%s line %d taps A on its own" % (
                    os.path.basename(path), a["line"])
            else:
                assert a["words"][0].startswith("dpad-"), "%s line %d taps %s" % (
                    os.path.basename(path), a["line"], a["words"][0])
            if b is not None and not (b["action"] == "tap" and b["words"][0] == "a-button"):
                assert b["time"] - a["time"] >= 4, "%s line %d" % (os.path.basename(path), b["line"])


@check
def a_final_menu_tap_of_a_needs_a_recent_move():
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path = os.path.join(d, "last.txt")
        for delay in (3, 4):
            written(path, "60 tap dpad-up # main menu [0x6]: up\n"
                    "+%d tap a-button # main menu [0x6]: choose\n" % delay)
            try:
                check_taps([path])
            except AssertionError as error:
                assert delay == 4 and "line 2 taps A on its own" in str(error), error
            else:
                assert delay == 3, "accepted a final tap of A four seconds after the move"


@check
def scripts_hold_buttons_past_a_slow_frame():
    """Checks that presses of A, B, X, Y and start other than taps last through a slow menu frame and leave time
    before the next timed press. A short press can fall between frames on a busy machine. A long hold acts only
    on the first frame, so it never repeats."""
    for path in scripts():
        ps = presses(steps_of(path))
        for a, b in zip(ps, ps[1:] + [None]):
            if a["action"] == "tap":
                continue  # one read, made in order (scripts_tap_the_dpad)
            if a["words"][0] in ("a-button", "b-button", "x-button", "y-button", "start-button"):
                hold = float(a["words"][1]) if len(a["words"]) > 1 else DEFAULT_HOLD_SECONDS
                assert hold >= 6, "%s line %d holds %s %g s" % (
                    os.path.basename(path), a["line"], a["words"][0], hold)
                if b is not None and b["time"] is not None:
                    # (a step in the game, time None, counts from the level's start)
                    assert b["time"] - a["time"] >= hold + 4, "%s line %d" % (os.path.basename(path), b["line"])


@check
def script_settings_line():
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = written(os.path.join(d, "s.txt"),
                    "# a test script\n# menus: --seconds 90 --env A=1 --env=B=--two --tag t\n"
                    "8 press start-button 3   # title screen [0x9]: start\n")
        own, problems = script_settings(p)
        assert not problems, problems
        assert own == {"--seconds": ["90"], "--env": ["A=1", "B=--two"], "--tag": ["t"]}, own
        written(p, "# a test script\n# menus: --define x=1 --seconds\n"
                "8 press start-button 3   # title screen: start\n")
        own, problems = script_settings(p)
        assert len(problems) == 2, problems
        steps, problems = check_script(PLAY, p)
        assert any("screen id" in why for _, why in problems), problems
        assert problems[-2:] == script_settings(p)[1]


@check
def a_held_dpad_press_is_refused():
    """Check that the runner accepts a d-pad tap but rejects a held press and reports its line.
    At slow frame rates, a held d-pad button moves the focus on the first read and on every read from the third on."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        script = os.path.join(d, "held.txt")
        for press, right in (("press dpad-up 8", False), ("pad 2 press dpad-down 1", False), ("tap dpad-up", True)):
            written(script, "# a d-pad test path\n60    press start-button 8    # title screen [0x9]: start\n"
                    "100   %s         # main menu [0x6]: up\n" % press)
            out = run_py("--dry-run", script)
            assert out.returncode == (0 if right else 1), (press, out.stdout + out.stderr)
            assert right or "held.txt: line 3: a d-pad button held down" in out.stdout, (press, out.stdout)


@check
def an_analog_down_keeps_its_pressure_and_pad():
    steps = [{"line": 1, "what": "left-trigger down 0.50", "pad": 2},
             {"line": 2, "what": "pad 3: a-button down 0.25"},
             {"line": 3, "what": "pad 3: a-button up"}]
    got = pad_presses({"summary": {"gamepad": steps}}, {"1": 7})
    assert [(p["line"], p["pad"], p["button"], p["what"]) for p in got] == [
        (7, 1, "left-trigger", "pad 2: left-trigger down 0.50"), (2, 2, "a-button", "pad 3: a-button down 0.25")], got


@check
def pad_steps_for_a_second_player():
    """A step of another gamepad (TIME pad N ACTION): every step gets its pad, 1 to 4, and one that no gamepad has is a
    problem. A script plugs each other pad in before its first press (the game sees an insertion at the plug). A press
    of pad 2 claims the game's read of pad 2, never the first pad's read of the same button; the runtime's 'pad N: '
    prefix, or a 'pad' of the report's own, gives a logged step its pad."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = written(os.path.join(d, "pads.txt"), "# pads\n"
                    "60 press start-button 8 # title [0x9]: start\n"
                    "90 pad 2 plug # [any]: in\n"
                    "100 pad 2 press a-button 8 # sign-in [0x1e]: A\n"
                    "120 tap dpad-down # main menu [0x6]: down\n"
                    "130 pad 4 tap dpad-up # main menu [0x6]: up\n"
                    "140 pad 5 tap dpad-up # main menu [0x6]: no such pad\n"
                    "150 pad two press a-button # main menu [0x6]: no number\n"
                    "160 pad 2 # main menu [0x6]: no action\n"
                    "180 pad 2 stick left 0 2 # main menu [0x6]: out of range\n"
                    "190 pad 2 release # main menu [0x6]: every button up\n")
        steps, problems = read_steps(PLAY, p)
        assert [(s["line"], s["pad"], s["action"]) for s in steps] == [
            (2, 1, "press"), (3, 2, "plug"), (4, 2, "press"), (5, 1, "tap"), (6, 4, "tap"), (11, 2, "release")], steps
        assert [line for line, _ in problems] == [7, 8, 9, 10], problems
        assert steps[2]["words"] == ["a-button", "8"] and steps[2]["time"] == 100.0, steps[2]
        # the scripts: each other pad is plugged in first, before its first press
        used = 0
        for script in scripts():
            st = steps_of(script)
            pads = sorted(set(x["pad"] for x in st))
            assert set(pads) <= {1, 2, 3, 4}, (os.path.basename(script), pads)
            for n in pads[1:]:
                used += 1
                mine = [x for x in st if x["pad"] == n]
                assert mine[0]["action"] == "plug", (os.path.basename(script), mine[0])
                first_main = next(x for x in st if x["pad"] == 1 and x["action"] in ("press", "tap"))
                # (a pad plugged in during a game counts from the level's start: after every step before the level)
                assert mine[0]["time"] is None or first_main["time"] < mine[0]["time"], os.path.basename(script)
        assert used >= 2, "no script gives the second pad a step"
    # the runtime's log: 'pad N: ' gives the pad; reads are claimed by pad
    report = {"summary": {"gamepad": [
        {"line": 4, "run second": 100.0, "what": "a-button down"},
        {"line": 5, "run second": 101.0, "what": "pad 2: a-button down"},
        {"line": 6, "run second": 102.0, "what": "pad 2 plugged in (its first step)"},
        {"line": 7, "run second": 103.0, "what": "pad 2: dpad-up tap (down for one read of the game)"},
        {"line": 7, "run second": 103.2, "what": "pad 2: dpad-up up (read by the game)"}]}}
    ps = pad_presses(report)
    assert [(x["line"], x["pad"], x["button"], x["what"]) for x in ps] == [
        (4, 0, "a-button", "a-button down"), (5, 1, "a-button", "pad 2: a-button down"),
        (7, 1, "dpad-up", "pad 2: dpad-up tap")], ps
    assert tap_releases(report) == {(7, "dpad-up"): [103.2]}, tap_releases(report)
    for lines in ({4: None, 7: 2}, {"4": None, "7": 2}):
        assert [p["line"] for p in pad_presses(report, lines)] == [None, 5, 2]
        assert tap_releases(report, lines) == {(2, "dpad-up"): [103.2]}
    reads = [{"button": "a-button", "gamepad": 1, "second": 101.2}, {"button": "a-button", "gamepad": 0,
                                                                     "second": 101.3},
             {"button": "dpad-up", "gamepad": 0, "second": 103.1}]
    got = reads_of_presses(ps, reads)
    assert got == [reads[1], reads[0], None], got
    # port/play's reader with the pad word: the step's own 'pad' (1 to 4) and its text without the prefix give the same
    own_pads = {"summary": {"gamepad": [
        {"line": 4, "run second": 100.0, "what": "a-button down", "pad": 1},
        {"line": 5, "run second": 101.0, "what": "a-button down", "pad": 2},
        {"line": 6, "run second": 102.0, "what": "plugged in (its first step)", "pad": 2},
        {"line": 7, "run second": 103.0, "what": "dpad-up tap (down for one read of the game)", "pad": 2},
        {"line": 7, "run second": 103.2, "what": "dpad-up up (read by the game)", "pad": 2}]}}
    assert pad_presses(own_pads) == ps, pad_presses(own_pads)
    assert tap_releases(own_pads) == {(7, "dpad-up"): [103.2]}, tap_releases(own_pads)
    assert reads_of_presses(pad_presses(own_pads), reads) == got
    # a pad out of range, or a true/false, is not a pad
    for bad in (0, 5, True, "2"):
        assert report_pad({"what": "a-button down", "pad": bad}) == (0, "a-button down"), bad


@check
def a_step_names_its_row():
    """Check the row number and row count in a step's note against the last focus reading at or before the button
    poll that precedes detection of the press.
    A '?' skips the check for that number. If the reading belongs to another screen, the runner reports no row.
    """
    for note, want in (("a [0x6 4/5]: b", [4, 5]), ("a [0x6 ?/5]", [None, 5]), ("a [0x6 2/?]", [2, None]),
                       ("a [0x6]", None), ("a [any]", None), ("a [0x6 4 of 5]", None), ("none", None)):
        assert expected_row(note) == want, (note, expected_row(note))
        assert expected_screen(note) == (MAIN_MENU if "[0x6" in note and " of " not in note else
                                               "any" if "any" in note else None), note
    report = {"summary": {"reached": {"seconds": 30.0}, "gamepad": [
        {"line": 1, "run second": 10.0, "what": "a-button down", "note": ""}]}}
    watch = [(0.0, {"5.4": MAIN_MENU}, {})]
    # A focus reading is [second, window, screen ID, row, rows]. Window 5.4 is channel 5's shared one (runner/screens.py).
    # (the press's own reading, at 10.1 s, already shows the row it moved to)
    reads = [{"button": "a-button", "gamepad": 0, "second": 10.1, "most": 1, "top": MAIN_MENU, "before": 10.05}]
    focus = [[1.0, "5.4", MAIN_MENU, 1, 5], [9.0, "5.4", MAIN_MENU, 4, 5], [10.1, "5.4", MAIN_MENU, 5, 5]]
    for row, readings, want in (("4/5", focus, "yes"), ("?/5", focus, "yes"), ("4/?", focus, "yes"),
                                ("5/5", focus, "no"), ("4/6", focus, "no"), ("4/5", [], "no row read"),
                                ("4/5", [[9.0, "5.4", CHOICE_DIALOG, 4, 5]], "no row read")):
        steps = [{"line": 1, "note": "main menu [0x6 %s]: A" % row}]
        got = press_rows(report, watch, {}, steps, reads, known=True, focus=readings)[0]
        assert got["row as expected"] == want and got["as expected"] == "yes", (row, readings, got)


@check
def ends_setting():
    """--ends takes a screen id, any or dashboard:REASON. Without it a script must end on the main menu unless it
    stops the program itself."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path = os.path.join(d, "x.txt")
        for value, good in (("0x10", True), ("any", True), ("lobby", False), ("", False), ("dashboard:6", True),
                            ("dashboard:", False), ("dashboard", False)):
            written(path, "# x\n# menus: --ends=%s\n60 press start-button 8 # title screen [0x9]: start\n" % value)
            problems = check_script(PLAY, path)[1]
            assert (not problems) == good, (value, problems)
    # a path that leaves the game is good when the game asked for the dashboard with the reason given, and only then
    left = {"presses": [], "screens": [], "settings": {"ends": "dashboard:6"}, "reads known": True}
    asked = "the run ended with exit 0 (run.log)"
    for stop, dashboard, want in ((asked, {"reason": 6, "page": "x"}, []),
                                  (asked, {"reason": 5, "page": "x"}, ["the run did not end by asking for"]),
                                  ("signal 11", None, ["the run did not end by asking for"]),
                                  (STILL_GOING, None, ["the run did not end by asking for"])):
        got = path_faults(dict(left, stop=stop, dashboard=dashboard))
        assert len(got) == len(want) and all(g.startswith(w) for g, w in zip(got, want)), (stop, dashboard, got)
    # a script that ends on presses naming no screen cannot say where it is; one whose program stops ends nowhere
    for path in scripts():
        if any(probe_name(s["note"]) == PROGRAM_STOPS for s in steps_of(path)):
            assert "--ends" not in script_settings(path)[0], path
            continue
        last = presses(steps_of(path))[-1]
        given = script_settings(path)[0].get("--ends")
        assert (expected_screen(last["note"]) == "any") == (given == ["any"]), (os.path.basename(path), given)
