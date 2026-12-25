"""The gamepad scripts, and the readers of them."""
import math
import os
import shutil
import subprocess
import tempfile
import textwrap

from harness import outcome, pad_script, script_copy
from tests.common import HERE, ROOT, Skip, check, scratch, scripts


@check
def scripts_read():
    for path in scripts():
        steps, problems = pad_script.read_script(path)
        name = os.path.relpath(path, ROOT)
        assert not problems, "%s: %s" % (name, problems)
        assert steps, "%s has no step" % name
        # each clock's own times in order
        for clock in ("seconds", "reads"):
            times = [s["time"] for s in steps if s["clock"] == clock and s["time"] is not None]
            assert times == sorted(times), "%s: %s steps out of time order" % (name, clock)
        for s in steps:
            assert s["note"], "%s line %d: no comment naming the screen it is for" % (name, s["line"])
            if s["action"] in ("press", "down", "up", "tap"):
                assert s["words"][0] in pad_script.BUTTONS
        with open(path) as f:
            first = f.readline()
        assert first.startswith("# port/play/scripts/%s:" % os.path.basename(path)), \
            "%s does not start with a comment saying what it is for" % name
        assert all(ord(c) < 128 for c in open(path).read()), "%s is not plain ASCII" % name


def waiting_steps(name):
    """A script whose lines wait for their screens, as [(screen, row, action, words)], a line for players as ("players",
    N, ...): none of them has a second, and what a line does to a row it waited for or moved to."""
    steps, problems = pad_script.read_script(os.path.join(pad_script.SCRIPTS, name + ".txt"))
    assert not problems, (name, problems)
    out = []
    for s in steps:
        assert s["wait"] and s["time"] is None and s["action"] in ("tap", "focus", "mark"), (name, s)
        words = s["wait"].split(":")
        out.append((words[0], int(words[1], 0), int(words[2]) if len(words) > 2 else None, s["action"], s["words"]))
    for a, b in zip(out, out[1:]):
        if a[3] == "focus":
            assert b[:4] == ("screen", a[1], int(a[4][0]), "tap"), \
                    "%s: a focus on a row, and no press there: %s" % (name, a)
        elif b[0] != "players" and a[3] == "tap":
            assert a[1] != b[1], "%s: a press on the screen the press before it leaves: %s" % (name, b)
    return out


# start-up to the main menu: start on the title, A on the new profile, start on its name, A on the offer of a build with
# the network
TO_MAIN_MENU = [("screen", 0x9, None, "tap", ["start-button"]), ("screen", 0xa, None, "focus", ["1"]),
                ("screen", 0xa, 1, "tap", ["a-button"]), ("screen", 0xa7, None, "tap", ["start-button"]),
                ("maybe", 0x14, None, "tap", ["a-button"])]


@check
def scripts_that_wait():
    """The campaign script and the system link pair wait for their screens: the same way to the main menu; then the
    campaign's screens to the level's load, or both copies to the list of games. The host makes a new game and starts it
    when a second player is there, the other copy joins the second game of its list."""
    def row(screen, n):
        return [("screen", screen, None, "focus", [str(n)]), ("screen", screen, n, "tap", ["a-button"])]
    a = ("screen", 0xb, None, "tap", ["a-button"])
    assert waiting_steps("campaign") == TO_MAIN_MENU + row(0x6, 1) + row(0xda, 1) + [a] + row(0xc, 2)
    both = TO_MAIN_MENU + row(0x6, 4) + [("screen", 0x1e, None, "tap", ["a-button"])]
    assert waiting_steps("system-link-host") == both + row(0xd, 1) + [("players", 2, None, "mark", [])] + row(0xe, 1)
    assert waiting_steps("system-link-join") == both + row(0xd, 2)


@check
def scripts_campaign_order():
    """The timed campaign scripts press start on the title screen first, then move only forward: start on the title and
    on the name keyboard, A on every other screen, at least 20 s apart (a menu frame takes up to a second in software
    and a press during a screen's change is lost), and nothing that goes back (B or back)."""
    for name in ("campaign-timed", "campaign-slow"):
        campaign_order(os.path.join(pad_script.SCRIPTS, name + ".txt"))


def campaign_order(path):
    steps, _ = pad_script.read_script(path)
    presses = [s for s in steps if s["action"] == "press"]
    assert presses[0]["words"][0] == "start-button", "the title screen waits for start"
    assert presses[0]["time"] >= 5, "the first press comes before the title screen can"
    buttons = [p["words"][0] for p in presses]
    assert set(buttons) <= {"start-button", "a-button"}, buttons
    assert buttons.count("start-button") == 2, "start on the title and on the name keyboard"
    assert buttons.index("start-button", 1) == 2, "the keyboard's start follows the profile's A"
    assert buttons.count("a-button") >= 5, "A on the profile, the main menu, campaign options, level and difficulty"
    for a, b in zip(presses, presses[1:]):
        assert b["time"] - a["time"] >= 20, "presses at %g and %g s are too close" % (a["time"], b["time"])
        assert a["time"] + float(a["words"][1] if len(a["words"]) > 1 else 0.5) < b["time"]
    # every press held long enough for a read of a slow frame to see it, at least 12 s up between two, and the first
    # press after the title screen has drawn (by 31 s on a busy machine; by about 50 s under the file trace, the slow
    # script's case)
    for p in presses:
        hold = float(p["words"][1] if len(p["words"]) > 1 else 0.5)
        assert hold >= 6, "line %d: a press held %g s can fall between two reads of a slow frame" % (p["line"], hold)
    for a, b in zip(presses, presses[1:]):
        assert b["time"] - a["time"] - float(a["words"][1]) >= 12, "too little time up between lines %d and %d" % (
            a["line"], b["line"])
    first = 55 if os.path.basename(path) == "campaign-slow.txt" else 28
    assert presses[0]["time"] >= first, "%s: the first press at %g s can come before the title screen" % (
        os.path.basename(path), presses[0]["time"])
    assert buttons.count("a-button") >= 8, "the five forward A presses and three spares"


@check
def scripts_resume():
    """The script for a run from a kept save: start on the title screen, one step down the profile
    list (its first entry makes a new profile), then A on the profile, the main menu and the campaign screen's
    first entry, each held and apart as the campaign script's presses are, and nothing after them (the driver
    plays on)."""
    steps, _ = pad_script.read_script(os.path.join(HERE, "scripts", "resume.txt"))
    assert [(s["action"], s["words"][0]) for s in steps] == \
        [("press", "start-button"), ("tap", "dpad-down")] + [("press", "a-button")] * 3, steps
    held = [s for s in steps if s["action"] == "press"]
    assert all(float(s["words"][1]) >= 6 for s in held) and steps[0]["time"] >= 28
    for a, b in zip(held, held[1:]):
        assert b["time"] - a["time"] >= 20 and b["time"] - a["time"] - float(a["words"][1]) >= 12
    assert steps[1]["time"] >= held[0]["time"] + float(held[0]["words"][1]) + 6 and \
        steps[1]["time"] + 5 <= held[1]["time"], "the step down between the start's release and the profile's A"


@check
def scripts_level_list():
    """The script for a run from the start of the last level a kept profile has come to: resume.txt's steps
    to the campaign screen, one step down there to the level list (its first entry is the saved game), then A on the
    entry, on the level the list opens on and on the difficulty; run.py's --difficulty finds its line."""
    path = os.path.join(HERE, "scripts", "level-list.txt")
    steps, resume = pad_script.read_script(path)[0], \
            pad_script.read_script(os.path.join(HERE, "scripts", "resume.txt"))[0]
    what = [(s["action"], s["words"][0], s["time"]) for s in steps]
    assert what[:4] == [(s["action"], s["words"][0], s["time"]) for s in resume[:4]], what
    assert [w[:2] for w in what[4:]] == [("tap", "dpad-down")] + [("press", "a-button")] * 3, what
    held = [s for s in steps if s["action"] == "press"]
    for a, b in zip(held, held[1:]):
        assert b["time"] - a["time"] >= 20 and b["time"] - a["time"] - float(a["words"][1]) >= 12
    assert held[2]["time"] + float(held[2]["words"][1]) + 6 <= steps[4]["time"] <= held[3]["time"] - 5, \
        "the step down between the main menu's A and the campaign screen's"
    with open(path) as f:
        easy = script_copy.with_difficulty(f.read(), "easy")
    tap = [l for l in easy.split("\n") if "tap dpad-up" in l]
    assert len(tap) == 1 and held[-2]["time"] + 12 <= float(tap[0].split()[0]) < held[-1]["time"], tap


@check
def scripts_tutorial():
    """tutorial.txt has campaign-timed.txt's presses at its times first, and nothing in the second level before 600 s.
    Then, in the file's order:

    - the look tests: four pushes, up, down, up and down, pitch only, full,
      in seconds (the look turns by the run's seconds) 15 s apart or more;
      the first three let go after 8 to 12 ticks (one held on past its
      test's pass runs into the next test, which wants the other way), the
      fourth held 3 s or more (a short one leaves the view above level);
    - the walk test's step forward, and from there on every step in the
      game's ticks, as the player moves by them: right, forward and back
      only, then a strafe right and a push forward into the console (into
      trigger volume 5, where the device test wants the player);
    - a wait of 200 ticks or more for the device test, and only then the
      look stick, at half deflection or less and in seconds, and the
      action button (X), each press held 4 ticks or more (the control takes
      a hold of several reads, not a tap), X pressed before any step; then
      steps along the console, right and left, each followed by a push
      forward into it, every push stopped after 8 ticks or fewer; the look
      stick centred;
    - the route to trigger volume 0: a step back off the console, moves
      left, forward and back, a last full push forward and left (left at
      0.6 or more), and, 2,500 ticks or more later, once the lift is up, a
      step right of 4 to 12 ticks on its top and one back off it of 45 to
      70 ticks (into volume 3, stopping in it: its wait wants the player
      and the second character there at once); both sticks centred at the
      end, nothing else pressed;
    - one `level5 mark` (the next level's play is the fifth level the
      runtime counts), and that level's steps counted from it."""
    menu = pad_script.read_script(os.path.join(pad_script.SCRIPTS, "campaign-timed.txt"))[0]
    path = os.path.join(pad_script.SCRIPTS, "tutorial.txt")
    steps, problems = pad_script.read_script(path)
    assert not problems, problems
    with open(path) as f:
        lines = f.readlines()

    def delay(s, clock="reads"):
        """The +N of a step timed in reads (or ticks), as a whole number."""
        text = lines[s["line"] - 1].split()[0]
        assert s["clock"] == clock and text.startswith("+") and text.endswith(clock[0]), (s["line"], text)
        return int(text[1:-1])
    key = [(s["time"], s["action"], s["words"]) for s in steps[:len(menu)]]
    assert key == [(s["time"], s["action"], s["words"]) for s in menu], \
            "the menus' presses differ from campaign-timed.txt"
    level = steps[len(menu):]
    assert level and level[0]["time"] is not None and level[0]["time"] >= 600, \
        "a push in the second level before its look tests begin"
    # one mark, at the fifth level the runtime counts (the next level's play), for that level's steps to count from
    marks = [s for s in level if s["action"] == "mark"]
    assert len(marks) == 1 and marks[0]["clock"] == "levels" and marks[0]["time"] == 5, \
        "not one `level5 mark` (the next level's play is the runtime's fifth level of the run)"
    for s in level:
        assert s["action"] in ("stick", "press", "mark"), s
        if s["action"] == "press":
            assert s["words"][0] == "x-button", s

    def pushed(s):
        return s["words"][1:] != ["0", "0"]

    def stick(s, which):
        return s["action"] == "stick" and s["words"][0] == which
    left = [s for s in level if stick(s, "left")]
    walk = left[0]
    assert pushed(walk) and walk["words"][1:] == ["0", "1"], "the walk test's step is not forward"
    looks = [s for s in level if stick(s, "right") and s["line"] < walk["line"]]
    pushes = [s for s in looks if pushed(s)]
    assert [float(s["words"][2]) > 0 for s in pushes] == [True, False, True, False], \
        "the look tests want up, down, up, down"
    assert all(s["words"][1] == "0" and abs(float(s["words"][2])) == 1 for s in pushes), "a look push not straight"
    assert all(s["clock"] == "seconds" and s["time"] is not None for s in pushes), "look pushes begin at a second"
    for a, b in zip(pushes, pushes[1:]):
        assert b["time"] - a["time"] >= 15, "look pushes at %g and %g s are too close" % (a["time"], b["time"])
    last_end = [s for s in looks if s["line"] > pushes[-1]["line"]][0]
    assert last_end["clock"] == "seconds" and last_end["time"] - pushes[-1]["time"] >= 3, \
        "the last look push held under 3 s"
    for p in pushes[:-1]:
        end = [s for s in looks if s["line"] > p["line"]][0]
        assert end["line"] == p["line"] + 1 and end["clock"] == "ticks", \
            "line %d: a look push not let go a number of ticks after it" % p["line"]
        assert 8 <= delay(end, "ticks") <= 12, \
            "line %d: a look push let go after under 8 ticks (short of its test) or over 12 (the next test " \
            "begins that long after a pass and wants the other way)" % p["line"]
    # the wait: the first centred look stick after the walk test, in reads
    wait = [s for s in level if stick(s, "right") and s["line"] > walk["line"]][0]
    assert wait["words"] == ["right", "0", "0"] and wait["clock"] == "ticks", wait
    assert delay(wait, "ticks") >= 200, "the wait for the device test is under 200 ticks"
    right = [s for s in level if stick(s, "right")]
    assert right[-1]["words"][1:] == ["0", "0"], "the look stick left pushed"
    route = [s for s in left if s["line"] < wait["line"]]
    steps_after = [s for s in left if wait["line"] < s["line"] < right[-1]["line"]]
    after_look = [s for s in left if s["line"] > right[-1]["line"]]
    # the next level's steps are the ones after the mark
    to_lift = [s for s in after_look if s["line"] < marks[0]["line"]]
    next_level = [s for s in after_look if s["line"] > marks[0]["line"]]
    assert next_level, "no steps for the next level"
    assert all(s["line"] < marks[0]["line"] for s in level if s["action"] == "press" or stick(s, "right")), \
        "a press or a look push after the mark (the next level's steps are walks)"
    assert steps_after, "no steps along the console after the wait"
    for moves in (route, steps_after, to_lift):
        for a, b in zip(moves, moves[1:]):
            assert pushed(a) != pushed(b), "line %d: a move not stopped before the next" % b["line"]
        assert moves and not pushed(moves[-1]), "the move stick left pushed"
        assert all(s["clock"] == "ticks" for s in moves[1:]), "a step after the walk test not timed in ticks"
    assert all(s["words"][1:] in (["1", "0"], ["0", "1"], ["0", "-1"]) for s in route if pushed(s)), \
        "a move of the route that is not right, forward or back"
    moved = [s for s in route if pushed(s)]
    assert len(moved) >= 5, "no route after the walk test"
    assert moved[-1]["words"][1:] == ["0", "1"] and moved[-2]["words"][1:] == ["1", "0"], \
        "the route does not end with a strafe right and a push forward into the console (volume 5)"
    stepped = [s for s in steps_after if pushed(s)]
    assert all(s["words"][1:] in (["1", "0"], ["-1", "0"], ["0", "1"]) for s in stepped), \
        "a step that is not right, left or forward"
    side = [s for s in stepped if s["words"][2] == "0"]
    assert set(s["words"][1] for s in side) == set(["1", "-1"]), "the steps do not cross back"
    for a, b in zip(stepped, stepped[1:]):
        assert (a["words"][2] == "0") != (b["words"][2] == "0"), \
            "line %d: a step to the side not followed by a push forward into the console" % b["line"]
    assert stepped[0]["words"][2] == "0", "the steps begin with a push forward"
    assert all(delay(s, "ticks") <= 8 for s in steps_after if not pushed(s)), "a step longer than 8 ticks"
    for s in level:
        if s["action"] == "press" or (stick(s, "right") and s["line"] > walk["line"]):
            assert s["line"] >= wait["line"], "line %d: the look or X before the route's end" % s["line"]
        if stick(s, "right") and s["line"] > walk["line"]:
            assert all(abs(float(v)) <= 0.5 for v in s["words"][1:]), "line %d: the look past half" % s["line"]
        first_x = min(x["line"] for x in level if x["action"] == "press")
        if stick(s, "right") and wait["line"] < s["line"] < first_x:
            assert s["clock"] == "seconds", \
                "line %d: the device test's look not timed in seconds (at half deflection the " \
                "view turns by seconds, and 155 ticks at 25 a second left it 40 degrees short)" % s["line"]
    presses = [s for s in level if s["action"] == "press"]
    assert presses, "no action press for the device test"
    if stepped:
        assert presses[0]["line"] < stepped[0]["line"], "no X while still, before the steps"
    for p in presses:
        held = p["words"][1]
        assert held.endswith("t") and int(held[:-1]) >= 4, \
            "line %d: X held under 4 of the game's ticks (the control wants a hold)" % p["line"]
        assert p["clock"] == "ticks", "line %d: X not timed in ticks" % p["line"]
    # the route to volume 0 after the steps along the console, then the step off the lift
    lift = [s for s in to_lift if pushed(s)]
    diagonal = [i for i, s in enumerate(lift) if "0" not in s["words"][1:]]
    assert len(diagonal) == 1 and diagonal[0] >= 2, \
        "the route to volume 0 does not end with one push forward and left"
    to_volume, off_lift = lift[:diagonal[0] + 1], lift[diagonal[0] + 1:]
    assert to_volume[0]["words"][1:] == ["0", "-1"], "the route to volume 0 does not begin with a step back"
    assert all(s["words"][1:] in (["-1", "0"], ["0", "1"], ["0", "-1"]) for s in to_volume[:-1]), \
        "a move of the route to volume 0 that is not left, forward or back"
    x, y = [float(v) for v in to_volume[-1]["words"][1:]]
    assert x <= -0.6 and y > 0 and abs(x * x + y * y - 1) < 0.05, \
        "the last push is not a full one forward and left, left at 0.6 or more (with less a run stalled beside the guide)"
    assert [s["words"][1:] for s in off_lift] == [["1", "0"], ["0", "-1"]], \
        "not a step right on the lift's top and then one back off it (into volume 3)"
    assert delay(off_lift[0], "ticks") >= 2500, \
        "the steps off the lift less than 2,500 ticks after the route: the lift is not up yet"
    stops = [s for s in to_lift if s["line"] > off_lift[0]["line"] and not pushed(s)]
    assert 4 <= delay(stops[0], "ticks") <= 12, \
        "the step right on the lift's top not 4 to 12 ticks (about 0.5)"
    assert 45 <= delay(stops[1], "ticks") <= 70, \
        "the step back off the lift not 45 to 70 ticks (55 put the player 0.95 into volume 3's 1.74)"
    assert stops[1] is to_lift[-1], "a step between the stop in volume 3 and the next level's"
    # the next level (script 337): a full push forward and left into trigger volume 27, a stop, a wait of 60 ticks or
    # more (its test every 10 ticks, then two devices and a 15-tick sleep), a full push forward and left on into volume
    # 28 and a stop, all in ticks (script 334's device wait wants the player still there)
    assert all(s["clock"] == "ticks" for s in next_level), "a step of the next level not timed in ticks"
    assert next_level[0]["line"] == marks[0]["line"] + 1 and 250 <= delay(next_level[0], "ticks") <= 450, \
        "the next level's first step not 250 to 450 ticks after its play's start (the player can " \
        "move from about its tick 250)"
    assert [pushed(s) for s in next_level[:4]] == [True, False, True, False], \
        "the next level does not begin with two pushes, each stopped (volume 27, then volume 28)"
    for s in next_level[0:4:2]:
        x, y = [float(v) for v in s["words"][1:]]
        bearing = math.degrees(math.atan2(-x, y))
        assert abs(x * x + y * y - 1) < 0.05 and 20 <= bearing <= 40, \
            "line %d: not a full push 20 to 40 degrees left of forward (volumes 27 and 28; the frame " \
            "from the start's settled facing)" % s["line"]
    walks = [delay(s, "ticks") for s in next_level[1:4:2]]
    assert 70 <= walks[0] <= 140, \
            "the walk into volume 27 not 70 to 140 ticks (its near side about 4.5 away, its middle 9.4)"
    assert 80 <= walks[1] <= 140, \
        "the walk on into volume 28 not 80 to 140 ticks (from volume 27's stop its middle is about 7.9 on, at 0.055 to 0.067 a tick)"
    assert delay(next_level[2], "ticks") >= 60, "the wait in volume 27 under 60 ticks"
    # whatever follows the stand in volume 28 begins 450 ticks or more after it (the device took 357 to 460 ticks to
    # come down while the player stood), is full pushes, and ends stopped
    rest = next_level[4:]
    if rest:
        assert pushed(rest[0]) and delay(rest[0], "ticks") >= 450, \
            "line %d: a step under 450 ticks after the stand in volume 28 (the device wait)" % rest[0]["line"]
        for s in rest:
            x, y = [float(v) for v in s["words"][1:]]
            assert not pushed(s) or abs(x * x + y * y - 1) < 0.05, "line %d: not a full push" % s["line"]
        assert not pushed(rest[-1]), "the move stick left pushed at the end"


@check
def scripts_end_the_film():
    """With the player's film files the game begins with a film of 18.6 s, which takes a button only once its map is
    read, and a start pressed in it ends it without reaching the title. So the run's copy of a kept script played at
    its own seconds taps X three times, 5 s apart or more, the last 8 s before the title's start, which comes at 30 s
    or later; every line after it is as far from it as in the kept script. The kept scripts have no such taps: the
    driver ends the film itself."""
    data = os.path.join(scratch(), "film-data")
    os.makedirs(os.path.join(data, "maps"), exist_ok=True)
    assert not script_copy.film_files(data) and not script_copy.film_files(None)
    os.makedirs(os.path.join(data, "other"), exist_ok=True)
    with open(os.path.join(data, "other", "made-up.bik"), "w"):
        pass
    assert script_copy.film_files(data)
    os.rename(os.path.join(data, "other", "made-up.bik"), os.path.join(data, "other", "MADE-UP.BIK"))
    assert script_copy.film_files(data), "a name in capitals, as some copies of a disc have them"
    names = sorted(n for n in os.listdir(pad_script.SCRIPTS) if n.endswith(".txt"))
    assert len(names) >= 13, names
    for name in names:
        with open(os.path.join(pad_script.SCRIPTS, name), encoding="ascii") as f:
            kept = f.read()
        # (one that waits for the title itself lets the film play)
        if pad_script.script_steps(kept.split("\n"))[0][0]["wait"]:
            assert script_copy.with_film(kept) == kept, name
            continue
        old, (new, problems) = pad_script.script_steps(kept.split("\n"))[0], \
                pad_script.script_steps(script_copy.with_film(kept).split("\n"))
        assert not problems and not any(s["words"] == ["x-button"] for s in old[:4]), (name, problems)
        film, rest = new[:3], new[3:]
        assert [(s["action"], s["words"]) for s in film] == [("tap", ["x-button"])] * 3, (name, film)
        title = rest[0]["time"]
        assert "title screen" in rest[0]["note"] and title == max(30.0, old[0]["time"]), (name, rest[0])
        assert [title - s["time"] for s in film] == [20.0, 14.0, 8.0], (name, film)
        assert len(rest) == len(old), name
        for a, b in zip(old, rest):
            moved = 0.0 if a["time"] is None or a["clock"] != "seconds" else title - old[0]["time"]
            assert [a[k] for k in ("clock", "pad", "action", "words",
                                   "note")] == [b[k] for k in ("clock", "pad", "action", "words", "note")], (name, a, b)
            assert (b["time"] is None) == (a["time"] is None) and \
                    (a["time"] is None or abs(b["time"] - a["time"] - moved) < 1e-3), (name, a, b)
    other = "# no such screen\n10 press a-button\n+5 tap b-button\n"
    assert script_copy.with_film(other) == other


@check
def scripts_main_menu():
    """The main-menu script presses start on the title, A on the profile choice and start on the name
    keyboard, each held longer than a slow menu frame and 30 s apart or more, and nothing after that: the game
    then waits on the main menu."""
    path = os.path.join(pad_script.SCRIPTS, "main-menu.txt")
    steps, problems = pad_script.read_script(path)
    assert not problems, problems
    presses = [s for s in steps if s["action"] == "press"]
    assert [p["words"][0] for p in presses] == ["start-button", "a-button", "start-button"]
    assert len(steps) == len(presses), "only presses: the gamepad is left with every button up"
    assert presses[0]["time"] >= 15, "the title screen takes start only once it is up"
    for p in presses:
        assert float(p["words"][1]) >= 4, "a press held shorter than a slow menu frame can be missed"
    for a, b in zip(presses, presses[1:]):
        assert b["time"] - a["time"] >= 30, "presses at %g and %g s are too close" % (a["time"], b["time"])
    assert "main menu" in presses[-1]["note"]


@check
def scripts_lobbies():
    """The split-screen and system-link scripts begin with main-menu.txt's three presses at its times, then move the
    focus with d-pad downs held 3 s or more and press A, 30 s apart or more, and end with A on the pregame lobby's first
    tab; the system-link one answers the native build's sign-in offer before its first d-pad step."""
    first = pad_script.read_script(os.path.join(pad_script.SCRIPTS, "main-menu.txt"))[0]
    for name, downs in (("split-screen", 2), ("system-link", 3)):
        steps, problems = pad_script.read_script(os.path.join(pad_script.SCRIPTS, name + ".txt"))
        assert not problems, (name, problems)
        assert all(s["action"] == "press" for s in steps), name
        head = [(s["time"], s["words"]) for s in steps[:3]]
        assert head == [(s["time"], s["words"]) for s in first], (name, head)
        rest = steps[3:]
        buttons = [s["words"][0] for s in rest]
        assert buttons.count("dpad-down") == downs, (name, buttons)
        assert set(buttons) <= {"a-button", "dpad-down"}, (name, buttons)
        for s in rest:
            if s["words"][0] == "dpad-down":
                assert float(s["words"][1]) >= 3, (name, s["time"])
        for a, b in zip(steps, steps[1:]):
            assert b["time"] - a["time"] >= 30, (name, a["time"], b["time"])
        assert buttons[-1] == "a-button" and "pregame lobby" in rest[-1]["note"], name
        if name == "system-link":
            assert buttons[0] == "a-button" and "sign-in" in rest[0]["note"]


@check
def scripts_two_copies_slow():
    """The timed two-copy scripts (for menu frames of 1 to 4 s with two copies at once): start, A, start, A on the
    native build's sign-in offer, then the main menu's move, two presses up, since its list wraps round from the first
    entry to the last, then A on system link and A on its profile choice, at the same times in both; the first press at
    55 s or later (after the title on that device), presses 40 s apart or more, start and A held 6 s or more, each of
    the main menu's two moves up a d-pad press of 2 to 4 s (one or two of the game's reads at that pace), the joining
    copy's list move one d-pad press down of 0.5 to 1.5 s (a stick push can fall between two reads there) at least 45 s
    after the host's new game, its A 0.5 to 2 s after the move is let go (a later read than the move's, and before the
    host's game can drop out of the list, which puts the focus back on the first entry), and the host's start at least
    90 s after the joining copy's A."""
    host = pad_script.read_script(os.path.join(pad_script.SCRIPTS, "system-link-host-slow.txt"))
    join = pad_script.read_script(os.path.join(pad_script.SCRIPTS, "system-link-join-slow.txt"))
    for steps, problems in (host, join):
        assert not problems, problems
        assert all(s["action"] == "press" for s in steps)
        assert steps[0]["time"] >= 55, "the first press before the title on main's device is lost"
        for a, b in zip(steps, steps[1:]):
            if a["words"][0] == "dpad-down":
                gap = b["time"] - a["time"] - float(a["words"][1])
                assert 0.5 <= gap <= 2, "A on a later read than the move's, before the list changes again"
            else:
                assert b["time"] - a["time"] >= 40, (a["time"], b["time"])
        for s in steps:
            if s["words"][0] in ("start-button", "a-button"):
                assert float(s["words"][1]) >= 6, s
    host, join = host[0], join[0]

    def key(s):
        return (s["time"], s["words"])
    shared = [key(s) for s in host[:8]]
    assert shared == [key(s) for s in join[:8]], "the two copies part before the list of games found"
    assert [w[0] for _, w in shared] == ["start-button", "a-button", "start-button", "a-button",
                                         "dpad-up", "dpad-up", "a-button", "a-button"], shared
    assert "sign-in" in host[3]["note"] and "system link" in host[6]["note"]
    assert [s["note"] for s in host[:8]] == [s["note"] for s in join[:8]]
    for s in host[4:6]:
        assert 2 <= float(s["words"][1]) <= 4, "one move: one or two of the game's reads at 1 to 4 s a frame"
    assert [s["words"][0] for s in host[8:]] == ["a-button", "a-button"]
    assert "new game" in host[8]["note"] and "pregame lobby" in host[9]["note"]
    assert [s["words"][0] for s in join[8:]] == ["dpad-down", "a-button"] and len(join) == 10
    assert 0.5 <= float(join[8]["words"][1]) <= 1.5, "one or two reads of the list's frames"
    assert "join" in join[9]["note"]
    assert join[8]["time"] - host[8]["time"] >= 45, "the host's game needs time to answer the list's search"
    assert host[9]["time"] - join[9]["time"] >= 90, "the host starts once the joining copy is in the lobby"


def runtime_steps(steps):
    """How many steps the runtime makes of a script's lines: a press is two, its release a step of its own;
    every other action is one."""
    return sum(2 if s["action"] == "press" else 1 for s in steps)


@check
def scripts_runtime_reader():
    """The runtime's own reader makes as many steps of each script as run.py counts (a press is two), and
    refuses what run.py refuses."""
    clang = shutil.which("clang")
    src = os.path.join(ROOT, "port", "runtime", "gamepad_script.c")
    if not clang or not os.path.exists(src):
        raise Skip("no clang or no port/runtime/gamepad_script.c")
    work = tempfile.mkdtemp(prefix="reader-", dir=scratch())
    try:
        cc = [clang, "--target=i686-linux-gnu", "-std=c99", "-O1", "-w", "-D_FILE_OFFSET_BITS=64",
              "-Iport/platform", "-Iport/runtime"]
        obj = os.path.join(work, "gamepad_script.o")
        p = subprocess.run(cc + ["-c", src, "-o", obj], cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            raise Skip("the runtime's reader does not build here: %s" % p.stderr.strip()[-200:])
        nm = subprocess.run(["nm", "-u", obj], capture_output=True, text=True).stdout.split()
        stubs = sorted(n for n in nm if n.startswith("port_"))
        with open(os.path.join(work, "check.c"), "w") as f:
            f.write("/* the runtime's script reader on each file named; the gamepad calls the\n"
                    "   reader never makes are empty */\n#include <stdio.h>\n"
                    "int port_gamepad_script_check(const char *path);\n")
            for n in stubs:
                if n == "port_gamepad_script_check":
                    continue
                f.write("void %s(void) {}\n" % n)
            f.write("int main(int argc, char **argv)\n{\n\tint i;\n\tfor (i = 1; i < argc; i++)\n"
                    "\t\tprintf(\"%d\\n\", port_gamepad_script_check(argv[i]));\n\treturn 0;\n}\n")
        exe = os.path.join(work, "check")
        p = subprocess.run(cc + [os.path.join(work, "check.c"), obj, "-o", exe, "-pthread"], cwd=ROOT,
                           capture_output=True, text=True)
        if p.returncode:
            raise Skip("the reader's check does not link here: %s" % p.stderr.strip()[-200:])
        bad = os.path.join(work, "bad.txt")
        with open(bad, "w") as f:
            f.write("1 press a-button\n2 press z-button\nlater press a-button\n3 press a-button 0\n"
                    "4 stick left 2 0\n5 jump\n6 down left-trigger 0.5\n+1 up left-trigger\n")
        reads = os.path.join(work, "reads.txt")
        with open(reads, "w") as f:
            f.write(READ_FORMS_GOOD)
        paths = scripts() + [bad, reads]
        if '"mark"' in open(src).read():
            # the forms counted in reads, once the runtime reads them
            pads = os.path.join(work, "pads.txt")
            with open(pads, "w") as f:
                f.write(PAD_FORMS_GOOD)
            paths.append(pads)
        waits = os.path.join(work, "waits.txt")
        with open(waits, "w") as f:
            f.write(WAIT_FORMS_GOOD + WAIT_FORMS_BAD)
        paths.append(waits)
        p = subprocess.run([exe] + paths, capture_output=True, text=True)
        counts = [int(x) for x in p.stdout.split()]
        for path, count in zip(paths, counts):
            steps, problems = pad_script.read_script(path)
            assert count == runtime_steps(steps), "%s: the runtime makes %d steps, run.py counts %d" % (
                os.path.relpath(path, ROOT), count, runtime_steps(steps))
        steps, problems = pad_script.read_script(bad)
        assert [n for n, _ in problems] == [2, 3, 4, 5, 6], problems
    finally:
        shutil.rmtree(work)


@check
def reader_refusals():
    work = tempfile.mkdtemp(prefix="reader-", dir=scratch())
    try:
        path = os.path.join(work, "s.txt")
        with open(path, "w") as f:
            f.write(textwrap.dedent("""\
                # a comment line
                8 press start-button 6   # title
                +10 press a-button       # ten seconds later
                20 down left-trigger 0.5 # half down
                21 up left-trigger
                22 stick right -1 1
                23 release
                24 unplug
                25 plug
                26 press a-button -1
                27 down a-button 2
                28 stick middle 0 0
                29 release now
                """))
        steps, problems = pad_script.read_script(path)
        assert [s["time"] for s in steps] == [8, 18, 20, 21, 22, 23, 24, 25]
        assert steps[0]["note"] == "title" and steps[1]["note"] == "ten seconds later"
        assert runtime_steps(steps) == 10
        assert [n for n, _ in problems] == [10, 11, 12, 13], problems
        assert pad_script.find_script("campaign") == os.path.join(pad_script.SCRIPTS, "campaign.txt")
        try:
            pad_script.find_script("no-such-script")
            raise AssertionError("an unknown script was found")
        except SystemExit:
            pass
    finally:
        shutil.rmtree(work)


# the forms counted in reads: the lines both readers take, and the ones they refuse
READ_FORMS_GOOD = textwrap.dedent("""\
    8 press start-button 6     # seconds
    600r tap start-button      # after the game's 600th read
    +3r tap dpad-down          # 3 reads later
    +2r press a-button 4r      # held 4 reads
    +0.5 stick left 0 1        # seconds after a line in reads: known only in the run
    +1 stick left 0 0          # the same clock as the line before, also known only in the run
    20 release                 # seconds again
    +2r tap x-button           # reads after a line in seconds
    """)
READ_FORMS_BAD = textwrap.dedent("""\
    30r plug
    31 press a-button 0r
    32 press a-button 2.5r
    33 tap a-button 2
    34r press z-button 4r
    """)


@check
def reader_reads():
    """The script forms counted in reads, in run.py's reader: times and holds in the game's reads (600r, +3r, press X
    4r) and tap; a +TIME on the other clock than the line before has no time before the run (None), nor has a +TIME
    after it on its clock; plug in reads, a hold of 0r or 2.5r, a tap with a hold and an unknown button are refused."""
    work = tempfile.mkdtemp(prefix="reader-", dir=scratch())
    try:
        path = os.path.join(work, "s.txt")
        with open(path, "w") as f:
            f.write(READ_FORMS_GOOD + READ_FORMS_BAD)
        steps, problems = pad_script.read_script(path)
        assert [s["line"] for s in steps] == list(range(1, 9)), steps
        assert [s["time"] for s in steps] == [8, 600, 603, 605, None, None, 20, None], [s["time"] for s in steps]
        assert [s["clock"] for s in steps] == ["seconds", "reads", "reads", "reads", "seconds", "seconds",
                                               "seconds", "reads"]
        assert [s["action"] for s in steps] == ["press", "tap", "tap", "press", "stick", "stick", "release", "tap"]
        assert steps[3]["words"] == ["a-button", "4r"]
        assert runtime_steps(steps) == 10, "a press is two steps, a tap one"
        assert [n for n, _ in problems] == [9, 10, 11, 12, 13], problems
        assert "plug takes a time in seconds" in problems[0][1]
    finally:
        shutil.rmtree(work)


# the forms for more pads, ticks and levels:
# the lines run.py's reader takes, and the ones the runtime refuses
PAD_FORMS_GOOD = textwrap.dedent("""\
    300 pad 2 tap a-button     # the second pad
    level mark                 # the next level's start
    +525t tap a-button         # that level's tick 525
    +30t press a-button 90t    # 30 ticks later, held 90 ticks
    level3 mark                # the third level since the script started
    +2r pad 4 plug             # the fourth pad's plug may be in reads
    20 pad 1 release           # pad 1 is the first pad
    """)
PAD_FORMS_BAD = textwrap.dedent("""\
    40 pad 5 tap a-button
    41 pad tap a-button
    level0 mark
    +level mark
    2.5t tap a-button
    42 mark now
    43r pad 1 plug
    44 pad 2
    """)


# lines that wait for a screen or for players, and the ones both readers refuse
WAIT_FORMS_GOOD = textwrap.dedent("""\
    screen:0x9 tap start-button # a screen, by its number
    screen:10 pad 2 focus 3     # in decimal; the row the focus is brought to
    screen:0xa:3 press a-button 2r
    +4r tap b-button            # reads after it: known only in the run
    maybe:0x14:1 tap a-button
    players:2 mark
    """)
WAIT_FORMS_BAD = textwrap.dedent("""\
    screen: mark
    screen:0x mark
    screen:title mark
    screen:9:0 mark
    screen:9: mark
    maybe:9:2:1 mark
    players:0 mark
    players:2:1 mark
    window:9 mark
    1 focus
    1 focus 0
    1 focus 2 3
    """)


@check
def reader_waits():
    """The lines that wait for a screen, for a row of its list or for players: no time before the run, the word they
    wait by kept; a screen with no number, row 0, no players and a focus on no row are refused."""
    path = os.path.join(scratch(), "waits.txt")
    with open(path, "w") as f:
        f.write(WAIT_FORMS_GOOD + WAIT_FORMS_BAD)
    steps, problems = pad_script.read_script(path)
    assert [(s["clock"], s["time"], s["wait"]) for s in steps] == [
        ("screens", None, "screen:0x9"), ("screens", None, "screen:10"), ("screens", None, "screen:0xa:3"),
        ("reads", None, None),
        ("screens", None, "maybe:0x14:1"), ("players", None, "players:2")], steps
    assert [(s["pad"], s["action"], s["words"]) for s in steps[:3]] == [
        (1, "tap", ["start-button"]), (2, "focus", ["3"]), (1, "press", ["a-button", "2r"])], steps
    assert [n for n, _ in problems] == list(range(7, 19)), problems
    m = outcome.PAD_RE.match("61.20 s (line 7, read 912, screen 0x6): a-button tap (down for one read of the game) (at "
                             "63.4 s of the run)")
    assert m and (m.group("line"), m.group("read"), m.group("run_time")) == ("7", "912", "63.4")


@check
def reader_pads_and_ticks():
    """run.py's reader takes the forms for more pads, ticks and levels as the runtime does: 'pad N' (1 to 4) before
    the action (the step keeps its pad), times and holds on the game's ticks (525t, +30t, press X 90t), level and
    levelN, and mark (an action with nothing after it); and refuses pad 5, pad with no number, level0, +level, 2.5t,
    a mark with more words, the first pad's plug in reads and a pad with no action. A level line's +Nt after it has
    no time before the run."""
    work = tempfile.mkdtemp(prefix="reader-", dir=scratch())
    try:
        path = os.path.join(work, "s.txt")
        with open(path, "w") as f:
            f.write(PAD_FORMS_GOOD + PAD_FORMS_BAD)
        steps, problems = pad_script.read_script(path)
        assert [s["line"] for s in steps] == list(range(1, 8)), steps
        assert [s["pad"] for s in steps] == [2, 1, 1, 1, 1, 4, 1]
        assert [s["clock"] for s in steps] == ["seconds", "levels", "ticks", "ticks", "levels", "reads", "seconds"]
        assert [s["time"] for s in steps] == [300, None, None, None, 3, None, 20], [s["time"] for s in steps]
        assert [s["action"] for s in steps] == ["tap", "mark", "tap", "press", "mark", "plug", "release"]
        assert steps[3]["words"] == ["a-button", "90t"] and steps[0]["words"] == ["a-button"]
        assert runtime_steps(steps) == 8, "a press is two steps, a mark one"
        assert [n for n, _ in problems] == list(range(8, 16)), problems
        assert problems[0][1] == problems[1][1] == "pad takes a number from 1 to 4"
        assert "plug takes a time in seconds" in problems[6][1]
        assert pad_script.read_script(os.path.join(pad_script.SCRIPTS, "campaign.txt"))[0][0]["pad"] == 1
        # 'level' alone as the script's first line: the next level, the first after the start
        with open(path, "w") as f:
            f.write("level mark\n+3t tap a-button\n")
        steps, problems = pad_script.read_script(path)
        assert not problems and [(s["time"], s["clock"]) for s in steps] == [(1, "levels"), (None, "ticks")]
        # now and now+TIME: from the moment the line is read, so with no time before the run, nor
        # has a +TIME after one
        with open(path, "w") as f:
            f.write("5 mark\nnow drop\n+0.4 tap a-button\nnow+30t mark\n+2t mark\nnow+2r tap a-button\n7 mark\n+1 "
                    "mark\nnow+ mark\nnowt mark\nnow+1.5t mark\n")
        steps, problems = pad_script.read_script(path)
        assert [s["time"] for s in steps] == [5, None, None, None, None, None, 7, 8], steps
        assert [s["clock"] for s in steps] == ["seconds"] * 3 + ["ticks"] * 2 + ["reads"] + ["seconds"] * 2
        assert [n for n, _ in problems] == [9, 10, 11], problems
        # scripts_runtime_reader counts these lines with the runtime too once its reader knows them
    finally:
        shutil.rmtree(work)
