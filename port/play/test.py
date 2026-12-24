#!/usr/bin/env python3
"""port/play/test.py: checks port/play's run harness and gamepad scripts
without the game's data.

    python3 port/play/test.py            # every check
    python3 port/play/test.py -k frames  # the checks whose name has 'frames'

The checks: every script in port/play/scripts reads with no problem, its
presses are the game's buttons in time order and each line says the
screen it is for; the runtime's own reader (port/runtime/gamepad_script.c,
built with clang for the 32-bit host when it is there) makes the same
number of steps of each script; run.py's reader refuses what the runtime
refuses; the harness's command and environment (no data unless asked, the
scratch root under build/, the script and the settings passed on); a whole
harness run against a stand-in for port/link.py that writes the files a
run writes (frames kept at the numbers and seconds asked, the stop's
function, offset, source file and call chain, the gamepad's steps with
their screens, the files by game path with map files by letter and never
by name, the scratch root deleted); the frame picture's counts and PNG
copy; the clean-up of kept frames; and the driver (drive.py) walked
through a made-up world, with run.py --drive's command and the wrapper's
words; and ways.py on a made-up map file.
Nothing here reads the game's data:
every HALO2_PORT_DRIVE_* setting is cleared first. Python 3, standard
library only; scratch files go to a temporary folder under build/play.
"""

import argparse
import fcntl
import itertools
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import textwrap
import threading
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True  # no __pycache__ left in port/play
import run  # noqa: E402  (port/play/run.py)
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)

for _name in list(os.environ):
    if _name.startswith("HALO2_PORT_DRIVE_") or _name == run.XBE_SETTING:
        del os.environ[_name]

CHECKS = []


def check(fn):
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    pass


def scripts():
    names = sorted(n for n in os.listdir(run.SCRIPTS) if n.endswith(".txt"))
    assert names, "port/play/scripts has no script"
    return [os.path.join(run.SCRIPTS, n) for n in names]


def write_bmp(path, width, height, pixel):
    """A 32-bit bitmap picture as the graphics device writes it: rows from
    the bottom up; pixel(x, y) gives (red, green, blue) for row y from the
    top."""
    rows = []
    for y in range(height - 1, -1, -1):
        row = bytearray()
        for x in range(width):
            r, g, b = pixel(x, y)
            row += bytes((b, g, r, 0xff))
        rows.append(bytes(row))
    body = b"".join(rows)
    head = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack(
        "<IiiHHIIiiII", 40, width, height, 1, 32, 0, len(body), 2835, 2835, 0, 0)
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(head + body)
    os.replace(tmp, path)


# ---------------------------------------------------------------- the scripts

@check
def scripts_read():
    for path in scripts():
        steps, problems = run.read_script(path)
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
                assert s["words"][0] in run.BUTTONS
        with open(path) as f:
            first = f.readline()
        assert first.startswith("# port/play/scripts/%s:" % os.path.basename(path)), \
            "%s does not start with a comment saying what it is for" % name
        assert all(ord(c) < 128 for c in open(path).read()), "%s is not plain ASCII" % name


def waiting_steps(name):
    """A script whose lines wait for their screens, as [(screen, row, action, words)], a line for players as ("players", N, ...):
    none of them has a second, and what a line does to a row it waited for or moved to."""
    steps, problems = run.read_script(os.path.join(run.SCRIPTS, name + ".txt"))
    assert not problems, (name, problems)
    out = []
    for s in steps:
        assert s["wait"] and s["time"] is None and s["action"] in ("tap", "focus", "mark"), (name, s)
        words = s["wait"].split(":")
        out.append((words[0], int(words[1], 0), int(words[2]) if len(words) > 2 else None, s["action"], s["words"]))
    for a, b in zip(out, out[1:]):
        if a[3] == "focus":
            assert b[:4] == ("screen", a[1], int(a[4][0]), "tap"), "%s: a focus on a row, and no press there: %s" % (name, a)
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
    campaign's screens to the level's load, or both copies to the list of games. The host makes a new game and starts it when
    a second player is there, the other copy joins the second game of its list."""
    def row(screen, n):
        return [("screen", screen, None, "focus", [str(n)]), ("screen", screen, n, "tap", ["a-button"])]
    a = ("screen", 0xb, None, "tap", ["a-button"])
    assert waiting_steps("campaign") == TO_MAIN_MENU + row(0x6, 1) + row(0xda, 1) + [a] + row(0xc, 2)
    both = TO_MAIN_MENU + row(0x6, 4) + [("screen", 0x1e, None, "tap", ["a-button"])]
    assert waiting_steps("system-link-host") == both + row(0xd, 1) + [("players", 2, None, "mark", [])] + row(0xe, 1)
    assert waiting_steps("system-link-join") == both + row(0xd, 2)


@check
def scripts_campaign_order():
    """The timed campaign scripts press start on the title screen first, then
    move only forward: start on the title and on the name keyboard, A on
    every other screen, at least 20 s apart (a menu frame takes up to a
    second in software and a press during a screen's change is lost), and
    nothing that goes back (B or back)."""
    for name in ("campaign-timed", "campaign-slow"):
        campaign_order(os.path.join(run.SCRIPTS, name + ".txt"))


def campaign_order(path):
    steps, _ = run.read_script(path)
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
    # every press held long enough for a read of
    # a slow frame to see it, at least 12 s up between two, and the first
    # press after the title screen has drawn in every run so far (by 31 s
    # with no file trace, main's device at a load of 90; by about 50 s
    # under the trace, the slow script's case)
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
    steps, _ = run.read_script(os.path.join(HERE, "scripts", "resume.txt"))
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
    steps, resume = run.read_script(path)[0], run.read_script(os.path.join(HERE, "scripts", "resume.txt"))[0]
    what = [(s["action"], s["words"][0], s["time"]) for s in steps]
    assert what[:4] == [(s["action"], s["words"][0], s["time"]) for s in resume[:4]], what
    assert [w[:2] for w in what[4:]] == [("tap", "dpad-down")] + [("press", "a-button")] * 3, what
    held = [s for s in steps if s["action"] == "press"]
    for a, b in zip(held, held[1:]):
        assert b["time"] - a["time"] >= 20 and b["time"] - a["time"] - float(a["words"][1]) >= 12
    assert held[2]["time"] + float(held[2]["words"][1]) + 6 <= steps[4]["time"] <= held[3]["time"] - 5, \
        "the step down between the main menu's A and the campaign screen's"
    with open(path) as f:
        easy = run.with_difficulty(f.read(), "easy")
    tap = [l for l in easy.split("\n") if "tap dpad-up" in l]
    assert len(tap) == 1 and held[-2]["time"] + 12 <= float(tap[0].split()[0]) < held[-1]["time"], tap


@check
def scripts_tutorial():
    """tutorial.txt has campaign-timed.txt's presses at its times first, and
    nothing in the second level before 600 s. Then, in the file's order:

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
    menu = run.read_script(os.path.join(run.SCRIPTS, "campaign-timed.txt"))[0]
    path = os.path.join(run.SCRIPTS, "tutorial.txt")
    steps, problems = run.read_script(path)
    assert not problems, problems
    with open(path) as f:
        lines = f.readlines()

    def delay(s, clock="reads"):
        """The +N of a step timed in reads (or ticks), as a whole number."""
        text = lines[s["line"] - 1].split()[0]
        assert s["clock"] == clock and text.startswith("+") and text.endswith(clock[0]), (s["line"], text)
        return int(text[1:-1])
    key = [(s["time"], s["action"], s["words"]) for s in steps[:len(menu)]]
    assert key == [(s["time"], s["action"], s["words"]) for s in menu], "the menus' presses differ from campaign-timed.txt"
    level = steps[len(menu):]
    assert level and level[0]["time"] is not None and level[0]["time"] >= 600, \
        "a push in the second level before its look tests begin"
    # one mark, at the fifth level the runtime counts (the next
    # level's play), for that level's steps to count from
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
    # the next level (script 337): a full push forward and left
    # into trigger volume 27, a stop, a wait of 60 ticks or more (its test
    # every 10 ticks, then two devices and a 15-tick sleep), a full push
    # forward and left on into volume 28 and a stop, all in ticks (script
    # 334's device wait wants the player still there)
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
    assert 70 <= walks[0] <= 140, "the walk into volume 27 not 70 to 140 ticks (its near side about 4.5 away, its middle 9.4)"
    assert 80 <= walks[1] <= 140, \
        "the walk on into volume 28 not 80 to 140 ticks (from volume 27's stop its middle is about 7.9 on, at 0.055 to 0.067 a tick)"
    assert delay(next_level[2], "ticks") >= 60, "the wait in volume 27 under 60 ticks"
    # whatever follows the stand in volume 28 begins 450 ticks or
    # more after it (the device took 357 to 460 ticks to come down while the
    # player stood), is full pushes, and ends stopped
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
    """With the player's film files the game begins with a film of 18.6 s, which takes a button only once its map is read, and
    a start pressed in it ends it without reaching the title. So the run's copy of a kept script played at its own seconds
    taps X three times, 5 s apart or more, the last 8 s before the title's start, which comes at 30 s or later; every line
    after it is as far from it as in the kept script. The kept scripts have no such taps: the driver ends the film itself."""
    data = os.path.join(scratch(), "film-data")
    os.makedirs(os.path.join(data, "maps"), exist_ok=True)
    assert not run.film_files(data) and not run.film_files(None)
    os.makedirs(os.path.join(data, "other"), exist_ok=True)
    with open(os.path.join(data, "other", "made-up.bik"), "w"):
        pass
    assert run.film_files(data)
    os.rename(os.path.join(data, "other", "made-up.bik"), os.path.join(data, "other", "MADE-UP.BIK"))
    assert run.film_files(data), "a name in capitals, as some copies of a disc have them"
    names = sorted(n for n in os.listdir(run.SCRIPTS) if n.endswith(".txt"))
    assert len(names) >= 13, names
    for name in names:
        with open(os.path.join(run.SCRIPTS, name), encoding="ascii") as f:
            kept = f.read()
        if run.script_steps(kept.split("\n"))[0][0]["wait"]:     # (one that waits for the title itself lets the film play)
            assert run.with_film(kept) == kept, name
            continue
        old, (new, problems) = run.script_steps(kept.split("\n"))[0], run.script_steps(run.with_film(kept).split("\n"))
        assert not problems and not any(s["words"] == ["x-button"] for s in old[:4]), (name, problems)
        film, rest = new[:3], new[3:]
        assert [(s["action"], s["words"]) for s in film] == [("tap", ["x-button"])] * 3, (name, film)
        title = rest[0]["time"]
        assert "title screen" in rest[0]["note"] and title == max(30.0, old[0]["time"]), (name, rest[0])
        assert [title - s["time"] for s in film] == [20.0, 14.0, 8.0], (name, film)
        assert len(rest) == len(old), name
        for a, b in zip(old, rest):
            moved = 0.0 if a["time"] is None or a["clock"] != "seconds" else title - old[0]["time"]
            assert [a[k] for k in ("clock", "pad", "action", "words", "note")] == [b[k] for k in ("clock", "pad", "action", "words", "note")], (name, a, b)
            assert (b["time"] is None) == (a["time"] is None) and (a["time"] is None or abs(b["time"] - a["time"] - moved) < 1e-3), (name, a, b)
    other = "# no such screen\n10 press a-button\n+5 tap b-button\n"
    assert run.with_film(other) == other


@check
def scripts_main_menu():
    """The main-menu script presses start on the title, A on the profile
    choice and start on the name keyboard, each held longer than a slow
    menu frame and 30 s apart or more, and nothing after that: the game
    then waits on the main menu."""
    path = os.path.join(run.SCRIPTS, "main-menu.txt")
    steps, problems = run.read_script(path)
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
    """The split-screen and system-link scripts begin with main-menu.txt's
    three presses at its times, then move the focus with d-pad downs held
    3 s or more and press A, 30 s apart or more, and end with A on the
    pregame lobby's first tab; the system-link one answers the native
    build's sign-in offer before its first d-pad step."""
    first = run.read_script(os.path.join(run.SCRIPTS, "main-menu.txt"))[0]
    for name, downs in (("split-screen", 2), ("system-link", 3)):
        steps, problems = run.read_script(os.path.join(run.SCRIPTS, name + ".txt"))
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
    """The timed two-copy scripts
    (for menu frames of 1 to 4 s with two copies at once): start, A, start, A on the native
    build's sign-in offer, then the main menu's move, two presses up,
    since its list wraps round from the first entry to the last, then A on system
    link and A on its profile choice, at the same times in both; the first press at 55 s or later (after the
    title on that device), presses 40 s apart or more, start and A held 6 s
    or more, each of the main menu's two moves up a d-pad press of 2 to 4 s
    (one or two of the game's reads at that pace), the joining copy's list
    move one d-pad press down of 0.5 to 1.5 s (a stick push can fall
    between two reads there) at least 45 s after the host's new game, its A
    0.5 to 2 s after the move is let go (a later read than the move's, and
    before the host's game can drop out of the list, which puts the focus
    back on the first entry), and the host's start at least 90 s after the
    joining copy's A."""
    host = run.read_script(os.path.join(run.SCRIPTS, "system-link-host-slow.txt"))
    join = run.read_script(os.path.join(run.SCRIPTS, "system-link-join-slow.txt"))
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


@check
def online_loopback():
    """--online-loopback: link.py's --online-native, the loopback address,
    this copy's base and the other copies' bases; a later --env wins;
    bad bases are refused."""
    out = os.path.join(scratch(), "dry")
    code, text = capture(["--script", "system-link-host", "--name", "host", "--online-loopback", "47300,47400",
                          "--out", out, "--dry-run"])
    assert code == 0
    words = line(text, "command: ").split()
    assert words.count("--online-native") == 1
    env = line(text, "run environment: ")
    for item in ("PORT_ONLINE_ADDRESS=127.0.0.1", "PORT_ONLINE_PORT_BASE=47300", "PORT_ONLINE_LINK_BASES=47400"):
        assert item in env, (item, env)
    settings = json.loads(line(text, "settings: "))
    assert settings["online_loopback"] == [47300, 47400]
    code, text = capture(["--name", "one", "--online-loopback", "47300", "--link-arg=--online-native",
                          "--env", "PORT_ONLINE_PORT_BASE=47500", "--out", out, "--dry-run"])
    assert line(text, "command: ").split().count("--online-native") == 1
    ns = argparse.Namespace(data=None, graphics="vulkan", keep_display=False,
                            env=json.loads(line(text, "settings: "))["env"])
    env = run.run_environment(ns)
    assert env["PORT_ONLINE_PORT_BASE"] == "47500" and "PORT_ONLINE_LINK_BASES" not in env
    for bad in ("47300,47300", "x", "", "64530", "-1"):
        try:
            run.main(["--name", "bad", "--online-loopback", bad, "--out", out, "--dry-run"])
            raise AssertionError("--online-loopback %r was taken" % bad)
        except SystemExit:
            pass
    # a run's own base must have the game's seven ports free; one
    # held by another process is named and the run refused before anything
    # is built or started
    import socket
    base = next(b for b in range(52000, 60000, 10) if not run.ports_in_use(b))
    held = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        held.bind((run.GAME_PORTS_ADDRESS, base + 1003))
        assert run.ports_in_use(base) == [base + 1003]
        try:
            run.main(["--name", "busy", "--no-data", "--online-loopback", "%d,%d" % (base, base + 100),
                      "--out", out, "--port-out", os.path.join(out, "port")])
            raise AssertionError("a run on a base whose port is held was started")
        except SystemExit as e:
            assert str(base + 1003) in str(e), e
        assert not os.path.exists(os.path.join(out, "busy")), "the refused run made its folder"
    finally:
        held.close()
    assert run.ports_in_use(base) == []


@check
def scripts_runtime_reader():
    """The runtime's own reader makes as many steps of each script as
    run.py counts (a press is two), and refuses what run.py refuses."""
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
            steps, problems = run.read_script(path)
            assert count == run.runtime_steps(steps), "%s: the runtime makes %d steps, run.py counts %d" % (
                os.path.relpath(path, ROOT), count, run.runtime_steps(steps))
        steps, problems = run.read_script(bad)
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
        steps, problems = run.read_script(path)
        assert [s["time"] for s in steps] == [8, 18, 20, 21, 22, 23, 24, 25]
        assert steps[0]["note"] == "title" and steps[1]["note"] == "ten seconds later"
        assert run.runtime_steps(steps) == 10
        assert [n for n, _ in problems] == [10, 11, 12, 13], problems
        assert run.find_script("campaign") == os.path.join(run.SCRIPTS, "campaign.txt")
        try:
            run.find_script("no-such-script")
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
    """The script forms counted in reads, in run.py's reader: times and holds in the game's reads (600r, +3r,
    press X 4r) and tap; a +TIME on the other clock than the line before
    has no time before the run (None), nor has a +TIME after it on its
    clock; plug in reads, a hold of 0r or 2.5r, a tap with a hold and an
    unknown button are refused."""
    work = tempfile.mkdtemp(prefix="reader-", dir=scratch())
    try:
        path = os.path.join(work, "s.txt")
        with open(path, "w") as f:
            f.write(READ_FORMS_GOOD + READ_FORMS_BAD)
        steps, problems = run.read_script(path)
        assert [s["line"] for s in steps] == list(range(1, 9)), steps
        assert [s["time"] for s in steps] == [8, 600, 603, 605, None, None, 20, None], [s["time"] for s in steps]
        assert [s["clock"] for s in steps] == ["seconds", "reads", "reads", "reads", "seconds", "seconds",
                                               "seconds", "reads"]
        assert [s["action"] for s in steps] == ["press", "tap", "tap", "press", "stick", "stick", "release", "tap"]
        assert steps[3]["words"] == ["a-button", "4r"]
        assert run.runtime_steps(steps) == 10, "a press is two steps, a tap one"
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
    steps, problems = run.read_script(path)
    assert [(s["clock"], s["time"], s["wait"]) for s in steps] == [
        ("screens", None, "screen:0x9"), ("screens", None, "screen:10"), ("screens", None, "screen:0xa:3"), ("reads", None, None),
        ("screens", None, "maybe:0x14:1"), ("players", None, "players:2")], steps
    assert [(s["pad"], s["action"], s["words"]) for s in steps[:3]] == [
        (1, "tap", ["start-button"]), (2, "focus", ["3"]), (1, "press", ["a-button", "2r"])], steps
    assert [n for n, _ in problems] == list(range(7, 19)), problems
    m = run.PAD_RE.match("61.20 s (line 7, read 912, screen 0x6): a-button tap (down for one read of the game) (at 63.4 s of the run)")
    assert m and (m.group("line"), m.group("read"), m.group("run_time")) == ("7", "912", "63.4")


@check
def reader_pads_and_ticks():
    """run.py's reader takes the forms for more pads, ticks and levels as the
    runtime does: 'pad N' (1 to 4) before the action (the step keeps its pad), times
    and holds on the game's ticks (525t, +30t, press X 90t), level and
    levelN, and mark (an action with nothing after it); and refuses pad 5,
    pad with no number, level0, +level, 2.5t, a mark with more words, the
    first pad's plug in reads and a pad with no action. A level line's +Nt
    after it has no time before the run."""
    work = tempfile.mkdtemp(prefix="reader-", dir=scratch())
    try:
        path = os.path.join(work, "s.txt")
        with open(path, "w") as f:
            f.write(PAD_FORMS_GOOD + PAD_FORMS_BAD)
        steps, problems = run.read_script(path)
        assert [s["line"] for s in steps] == list(range(1, 8)), steps
        assert [s["pad"] for s in steps] == [2, 1, 1, 1, 1, 4, 1]
        assert [s["clock"] for s in steps] == ["seconds", "levels", "ticks", "ticks", "levels", "reads", "seconds"]
        assert [s["time"] for s in steps] == [300, None, None, None, 3, None, 20], [s["time"] for s in steps]
        assert [s["action"] for s in steps] == ["tap", "mark", "tap", "press", "mark", "plug", "release"]
        assert steps[3]["words"] == ["a-button", "90t"] and steps[0]["words"] == ["a-button"]
        assert run.runtime_steps(steps) == 8, "a press is two steps, a mark one"
        assert [n for n, _ in problems] == list(range(8, 16)), problems
        assert problems[0][1] == problems[1][1] == "pad takes a number from 1 to 4"
        assert "plug takes a time in seconds" in problems[6][1]
        assert run.read_script(os.path.join(run.SCRIPTS, "campaign.txt"))[0][0]["pad"] == 1
        # 'level' alone as the script's first line: the next level, the first after the start
        with open(path, "w") as f:
            f.write("level mark\n+3t tap a-button\n")
        steps, problems = run.read_script(path)
        assert not problems and [(s["time"], s["clock"]) for s in steps] == [(1, "levels"), (None, "ticks")]
        # now and now+TIME: from the moment the line is read, so with no time before the run, nor
        # has a +TIME after one
        with open(path, "w") as f:
            f.write("5 mark\nnow drop\n+0.4 tap a-button\nnow+30t mark\n+2t mark\nnow+2r tap a-button\n7 mark\n+1 mark\n"
                    "now+ mark\nnowt mark\nnow+1.5t mark\n")
        steps, problems = run.read_script(path)
        assert [s["time"] for s in steps] == [5, None, None, None, None, None, 7, 8], steps
        assert [s["clock"] for s in steps] == ["seconds"] * 3 + ["ticks"] * 2 + ["reads"] + ["seconds"] * 2
        assert [n for n, _ in problems] == [9, 10, 11], problems
        # scripts_runtime_reader counts these lines with the runtime too once
        # its reader knows them
    finally:
        shutil.rmtree(work)


@check
def network_bases():
    """port/play names the
    network port bases its runs take (PLAY_BASES) and those other lanes'
    runs take (OTHER_LANE_BASES); no two clash (a base takes the game's
    ports 1000 to 1006 above it), every base a command in the README or
    run.py gives is one of port/play's, and the README's table lists
    them all."""
    assert run.bases_clash(48300, 48306) and not run.bases_clash(48300, 48307)
    assert run.bases_clash(48306, 48300) and run.bases_clash(48300, 48300)
    for a, b in itertools.combinations(list(run.PLAY_BASES) + list(run.OTHER_LANE_BASES), 2):
        assert not run.bases_clash(a, b), "bases %d and %d share a game port" % (a, b)
    for b in list(run.PLAY_BASES) + list(run.OTHER_LANE_BASES):
        assert 0 <= b <= run.LOOPBACK_BASE_MAX, b
    assert 48400 not in run.PLAY_BASES and 48300 not in run.PLAY_BASES
    readme = open(os.path.join(HERE, "README.md")).read()
    text = readme + open(os.path.join(HERE, "run.py")).read()
    given = [int(b) for m in re.finditer(r"--online-loopback (\d+(?:,\d+)*)", text) for b in m.group(1).split(",")]
    assert given, "no command with --online-loopback found"
    for b in given:
        assert b in run.PLAY_BASES, "a command on base %d, not one of port/play's (PLAY_BASES)" % b
    table = readme[readme.index("**Network port bases**"):]
    table = table[:table.index("\n\n", table.index("| Base |"))]
    for b in list(run.PLAY_BASES) + list(run.OTHER_LANE_BASES):
        assert str(b) in table, "the README's bases table leaves out %d" % b


# ---------------------------------------------------------------- the harness

_SCRATCH = []


def scratch():
    if not _SCRATCH:
        base = os.path.join(ROOT, "build", "play")
        os.makedirs(base, exist_ok=True)
        _SCRATCH.append(tempfile.mkdtemp(prefix="test-", dir=base))
    return _SCRATCH[0]


def capture(argv):
    import io
    import contextlib
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        code = run.main(argv)
    return code, out.getvalue()


@check
def harness_dry_run():
    out = os.path.join(scratch(), "dry")
    code, text = capture(["--script", "campaign", "--name", "dry", "--seconds", "90", "--every", "5",
                          "--stand-in", "g_484b38", "--define", "X=1", "--out", out, "--dry-run"])
    assert code == 0
    cmd = text.splitlines()[0]
    assert cmd.startswith("command: ")
    words = cmd[len("command: "):].split()
    assert os.path.samefile(words[1], os.path.join(ROOT, "port", "link.py"))
    for a, b in (("--run", "90"), ("--tag", "play-dry"), ("--stand-in", "g_484b38"), ("--define", "X=1"),
                 ("--compiler", "clang"), ("--port-opt", "3")):
        assert words[words.index(a) + 1] == b, (a, words)
    assert "--reuse" in words and "--frame" in words and "--trace-files" in words
    script = words[words.index("--pad-script") + 1]
    assert os.path.samefile(script, os.path.join(run.SCRIPTS, "campaign.txt"))
    root = words[words.index("--port-root") + 1]
    assert root == os.path.join(out, "dry", "root"), root
    env = line(text, "run environment: ")
    assert "HALO2_PORT_DRIVE_D" not in env, "a run with no data asked must not get a d: folder"
    assert "HALO2_PORT_GRAPHICS=vulkan" in env
    assert line(text, "display settings: ").startswith("taken out")
    settings = json.loads(line(text, "settings: "))
    assert settings["data"] is False and settings["steps"] == len(run.read_script(script)[0])
    # data asked: d: is the folder; a folder without a maps folder is refused
    data = os.path.join(scratch(), "data")
    os.makedirs(os.path.join(data, "maps"), exist_ok=True)
    code, text = capture(["--name", "dry", "--out", out, "--data", data, "--graphics", "software",
                          "--no-trace", "--dry-run"])
    env = line(text, "run environment: ")
    assert "HALO2_PORT_DRIVE_D=(the data folder)" in env and "GRAPHICS" not in env
    assert "--trace-files" not in text.splitlines()[0] and "--frame" not in text.splitlines()[0]
    try:
        run.main(["--name", "dry", "--out", out, "--data", scratch(), "--dry-run"])
        raise AssertionError("a data folder without maps was taken")
    except SystemExit:
        pass
    # no time limit: link.py's run gets one it never reaches
    code, text = capture(["--script", "main-menu", "--name", "dry", "--seconds", "0", "--out", out, "--dry-run",
                          "--env", "PORT_ONLINE_ADDRESS=127.0.0.1", "--link-arg=--online-native"])
    words = line(text, "command: ").split()
    assert int(words[words.index("--run") + 1]) == run.NO_LIMIT_SECONDS >= 10 ** 8
    # a run setting and a link.py option given on the command line are shown and kept with the run
    assert "--online-native" in words
    assert "PORT_ONLINE_ADDRESS=127.0.0.1" in line(text, "run environment: ")
    settings = json.loads(line(text, "settings: "))
    assert settings["env"] == ["PORT_ONLINE_ADDRESS=127.0.0.1"] and settings["link_args"] == ["--online-native"]
    report = run.report_text(settings, {}, [])
    assert "run settings PORT_ONLINE_ADDRESS=127.0.0.1; link.py options --online-native" in report
    try:
        run.main(["--name", "dry", "--out", out, "--seconds", "-1", "--dry-run"])
        raise AssertionError("a time limit below 0 was taken")
    except SystemExit:
        pass
    # the display settings stay only when asked
    saved = os.environ.get("DISPLAY")
    os.environ["DISPLAY"] = ":99"
    try:
        ns = argparse.Namespace(data=None, graphics="vulkan", env=[], keep_display=False)
        assert "DISPLAY" not in run.run_environment(ns)
        ns.keep_display = True
        assert run.run_environment(ns)["DISPLAY"] == ":99"
    finally:
        if saved is None:
            del os.environ["DISPLAY"]
        else:
            os.environ["DISPLAY"] = saved


def line(text, prefix):
    """The dry run's line that starts with PREFIX, without it."""
    found = [x[len(prefix):] for x in text.splitlines() if x.startswith(prefix)]
    assert len(found) == 1, (prefix, text)
    return found[0]


FAKE_LINK = r'''
# a stand-in for port/link.py in port/play/test.py: writes what a run writes
import os, sys, time, struct, json
args = sys.argv[1:]
def opt(name):
    return args[args.index(name) + 1] if name in args else None
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, "port-out", opt("--tag"))
rdir = os.path.join(out, "run")
os.makedirs(out, exist_ok=True)
kept = os.environ.get("HALO2_PORT_DRIVE_N")
kept_z = os.environ.get("HALO2_PORT_DRIVE_Z")
with open(os.path.join(here, "seen.json"), "w") as f:
    json.dump({"args": args, "drive": os.environ.get("HALO2_PORT_DRIVE_D"),
               "graphics": os.environ.get("HALO2_PORT_GRAPHICS"),
               "cache": [kept_z, kept], "keeps": os.environ.get("HALO2_PORT_KEEP_COPIES"),
               "cached": sorted(os.listdir(kept)) if kept and os.path.isdir(kept) else None,
               "cached z": sorted(os.listdir(kept_z)) if kept_z and os.path.isdir(kept_z) else None,
               "preferences": open(os.path.join(kept_z, "preferences.dat")).read()
               if kept_z and os.path.isfile(os.path.join(kept_z, "preferences.dat")) else None}, f)
if kept:
    with open(os.path.join(kept, "cache000.map"), "w") as f:   # a copy the game would make
        f.write("x")
if kept_z and os.path.isdir(kept_z):
    for name in ("preferences.dat", "cache001.map"):           # what the game writes on z: as a game starts
        with open(os.path.join(kept_z, name), "w") as f:
            f.write("y")
time.sleep(0.6)                       # the link
os.makedirs(rdir, exist_ok=True)
root = opt("--port-root")
for d in ("z", "n"):
    os.makedirs(os.path.join(root, d), exist_ok=True)
def write_bmp(path, n):
    body = b"".join(bytes((y * 40, x * 30, n * 20 % 256, 255)) if x < n % 8 else bytes(4)
                    for y in range(5, -1, -1) for x in range(8))
    head = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack(
        "<IiiHHIIiiII", 40, 8, 6, 1, 32, 0, len(body), 2835, 2835, 0, 0)
    with open(path + ".tmp", "wb") as f:
        f.write(head + body)
    os.replace(path + ".tmp", path)
frame = os.path.join(rdir, "frame.bmp")
for n in range(1, 13):                # a frame every 0.3 s, its number in the note
    write_bmp(frame, n)
    with open(frame + ".txt.tmp", "w") as f:
        f.write("backend\tvulkan\nframe\t%d\nsize\t8 x 6\n" % n)
    os.replace(frame + ".txt.tmp", frame + ".txt")
    time.sleep(0.3)
for d in ("z", "n"):
    os.rmdir(os.path.join(root, d))
with open(os.path.join(out, "run.txt"), "w") as f:
    f.write("image-run.elf linked; the run stopped at signal 11 in havok_island_solve_constraints+0x2d "
            "(src/havok_island_constraint_solver.cpp): a write at address 0x10; files the run opened: "
            "d: 3 files (secret_name.map)\n")
    f.write("pad\truntime\t8.00 s (line 6): start-button down (at 8.4 s of the run)\t\t\n")
    f.write("pad\truntime\t11.00 s (line 6): start-button up (at 11.5 s of the run)\t\t\n")
    f.write("pad\truntime\t12.00 s (line 7, read 61): dpad-down tap (at 12.5 s of the run)\t\t\n")
    f.write("pad\truntime\t13.00 s (line 9, tick 525 of level 3): pad 2: a-button tap (at 13.5 s of the run)\t\t\n")
    f.write("pad\truntime\t14.00 s (line 8, level 3, its tick 0): mark (at 14.5 s of the run)\t\t\n")
    f.write("signal\t11\thavok_island_solve_constraints+0x2d (src/havok_island_constraint_solver.cpp)\ta write at address 0x10\t\n")
    f.write("stack\t\tfunction_3193c0+0x88 (src/havok_motion_accessors.cpp)\t\t\n")
    f.write("frame\t1\tfunction_3193c0+0x88 (src/havok_motion_accessors.cpp)\t\t\n")
    f.write("frame\t2\tc_havok_island_integrator::havok_island_integrate+0x1f1 (src/havok_island_integration.cpp)\t\t\n")
with open(os.path.join(out, "script-bodies.txt"), "w") as f:
    f.write("script 0 type 0 return 4\n")
with open(os.path.join(out, "progress.tsv"), "w") as f:
    f.write("seconds\tframes presented\tclears\timmediate primitives\tdraw calls\tmixer frame\n")
    f.write("0.00\t0\t0\t0\t0\t0\n1.10\t5\t5\t0\t7\t3\n2.50\t12\t12\t0\t40\t9\n3.90\t12\t12\t0\t40\t9\n")
with open(os.path.join(out, "files.tsv"), "w") as f:
    f.write("drive\tpath in the drive's folder\topens\tfailed opens\topens for writing\tfirst failure\t"
            "bytes now\tkind\n")
    f.write("d\tmaps/secret_name.map\t2\t0\t0\t\t1000\tfile\n")
    f.write("d\tmaps/other_secret.map\t1\t0\t0\t\t2000\tfile\n")
    f.write("d\tmaps/missing.bin\t1\t1\t0\tENOENT\t\tfile\n")
    f.write("u\tprofiles\t1\t0\t1\t\t\tfolder\n")
    f.write("z\tcache000.map\t1\t0\t1\t\t\tfile\n")
'''
# the same stand-in for the checks that look at no frame: one frame, not twelve, and a shorter link
QUICK_LINK = FAKE_LINK.replace("for n in range(1, 13):", "for n in range(1, 2):").replace(
    "time.sleep(0.6)", "time.sleep(0.05)").replace("time.sleep(0.3)", "time.sleep(0.05)")


@check
def harness_whole_run():
    """run.py against a stand-in link: frames kept by number, by second and
    every second; the report's stop, chain, gamepad, files and map
    letters; the scratch root deleted; d: passed on."""
    work = os.path.join(scratch(), "whole")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(FAKE_LINK)
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "maps"))
    script = os.path.join(work, "pad.txt")
    with open(script, "w") as f:
        f.write("# port/play/scripts/pad.txt: test\n\n\n\n\n8 press start-button 3  # title screen\n")
    code, text = capture(["--name", "w", "--tag", "t", "--script", script, "--seconds", "5",
                          "--frames", "3,7", "--at", "2.5", "--png", "--data", data, "--link", fake,
                          "--out", os.path.join(work, "play"), "--port-out", os.path.join(work, "port-out")])
    assert code == 0
    seen = json.load(open(os.path.join(work, "seen.json")))
    assert seen["drive"] == data and seen["graphics"] == "vulkan"
    run_dir = os.path.join(work, "play", "w")
    assert not os.path.exists(os.path.join(run_dir, "root")), "the scratch root was left"
    rep = json.load(open(os.path.join(run_dir, "report.json")))
    kept = [f["number"] for f in rep["frames"]]
    assert kept and kept[0] >= 3 and any(n >= 7 for n in kept), kept
    assert len(kept) <= 4, kept
    for f in rep["frames"]:
        assert f["size"] == "8 x 6" and f["pixels"] == 48
        assert os.path.exists(os.path.join(ROOT, f["file"]))
        png = os.path.join(ROOT, f["file"])[:-4] + ".png"
        with open(png, "rb") as p:
            head = p.read(24)
        assert head[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", head[16:24]) == (8, 6)
    s = rep["summary"]
    assert s["reached"]["frames"] == 12 and s["reached"]["frames_last_changed"] == 2.5
    assert s["reached"]["draw calls"] == 40
    stop = s["stop"]
    assert stop["signal"] == 11 and stop["what"] == "a write at address 0x10"
    assert stop["at"]["function"] == "havok_island_solve_constraints" and stop["at"]["offset"] == "0x2d"
    assert stop["at"]["source"] == "src/havok_island_constraint_solver.cpp"
    assert [c["function"] for c in stop["chain"]] == ["function_3193c0", "c_havok_island_integrator::havok_island_integrate"]
    assert s["gamepad"][0]["note"] == "title screen" and s["gamepad"][0]["run second"] == 8.4
    # a step timed in the game's reads (the log form) keeps its read
    assert "read" not in s["gamepad"][0]
    assert s["gamepad"][2]["line"] == 7 and s["gamepad"][2]["read"] == 61 and s["gamepad"][2]["run second"] == 12.5
    # the log forms: a step on the game's ticks or levels gives
    # its tick and level, a step of another pad names it
    g = s["gamepad"][3]
    assert (g["line"], g["tick"], g["level"], g["pad"], g["what"], g["run second"]) == (
        9, 525, 3, 2, "a-button tap", 13.5), g
    g = s["gamepad"][4]
    assert (g["line"], g["tick"], g["level"], g["what"]) == (8, 0, 3, "mark") and "pad" not in g, g
    # the script bodies the link wrote are kept with the run
    assert os.path.exists(os.path.join(run_dir, "script-bodies.txt")), "script-bodies.txt not kept"
    paths = [run.game_path(f) for f in s["files"]]
    assert paths[0] == "d:\\maps\\[map A]" and paths[1] == "d:\\maps\\[map B]", paths
    assert run.file_result(s["files"][2]).startswith("opened 0, failed 1 (ENOENT)")
    assert paths[4] == "z:\\cache000.map", "the game's own cache partition keeps its name"
    report = open(os.path.join(run_dir, "report.txt")).read()
    for secret in ("secret_name", "other_secret"):
        assert secret not in report and secret not in json.dumps(rep), "a map file named in the report"
    assert "havok_island_solve_constraints+0x2d (src/havok_island_constraint_solver.cpp)" in report
    assert "pad 2: a-button tap" in report and "tick 525 of level 3" in report
    # the letters stay with their maps from run to run
    letters = run.MapLetters(os.path.join(work, "play", "map-letters.tsv"))
    assert letters.letter("maps/other_secret.map") == "map B" and letters.letter("x/new.map") == "map C"
    # the report again from the kept files
    code, text = capture(["--name", "w", "--tag", "t", "--report-only", "--out", os.path.join(work, "play"),
                          "--port-out", os.path.join(work, "port-out"), "--link", fake])
    assert code == 0 and "havok_island_solve_constraints" in text
    # the clean-up: frames and roots go, reports stay
    assert run.clean(os.path.join(work, "play")) >= 1
    assert not os.path.exists(os.path.join(run_dir, "frames"))
    assert os.path.exists(os.path.join(run_dir, "report.txt"))


@check
def ended_row():
    """run.txt's `ended` row (its kind in
    field 1, its words in field 2) gives the stop when no signal or missing
    function row does, in place of the summary line's words; the summary
    line's words stay the fallback for a run.txt without the row, and a
    signal row's stop keeps the ended row beside it. The report shows it."""
    work = os.path.join(scratch(), "ended")
    letters = run.MapLetters(os.path.join(work, "letters.tsv"))

    def stop_of(name, rows, note):
        tag_dir = os.path.join(work, name)
        os.makedirs(tag_dir)
        with open(os.path.join(tag_dir, "run.txt"), "w") as f:
            f.write(note + "\n" + "".join("\t".join(r) + "\n" for r in rows))
        return run.summarise(tag_dir, letters)["stop"]
    note = "image-run.elf linked; the run ended by itself with status 3 after 9 s; 2 threads"
    s = stop_of("a", [("ended", "exit", "the program ended through exit with status 3 after 9 s")], note)
    assert s["text"] == "the program ended through exit with status 3 after 9 s", s
    assert s["ended"] == {"kind": "exit", "words": "the program ended through exit with status 3 after 9 s"}
    s = stop_of("b", [], note)
    assert s["text"] == "the run ended by itself with status 3 after 9 s" and "ended" not in s, s
    s = stop_of("c", [("signal", "11", "havok_island_solve_constraints+0x2d (src/havok_island_constraint_solver.cpp)", "a fault"),
                      ("ended", "signal", "signal 11 in the game's code")], note)
    assert s["signal"] == 11 and s["at"]["function"] == "havok_island_solve_constraints", s
    assert s["ended"]["kind"] == "signal", s
    s = stop_of("d", [("ended", "time limit")], note)
    assert s["text"] == "time limit" and s["ended"]["words"] == "", s
    text = run.report_text({"name": "e", "script": None, "seconds": 9, "graphics": "software",
                            "port_opt": "3", "data": False, "stand_ins": [], "defines": [], "trace": False},
                           {"stop": stop_of("e", [("ended", "exit", "the words")], note)}, [])
    assert "stopped: the words" in text and "ended (run.txt's ended row): exit: the words" in text, text


HANGING_LINK = r'''
# a stand-in for port/link.py in port/play/test.py: a run that never ends,
# with a child of its own (as link.py runs the game's image)
import os, subprocess, sys, time
args = sys.argv[1:]
root = args[args.index("--port-root") + 1]
os.makedirs(os.path.join(root, "z"), exist_ok=True)
child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(300)"])
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "child.pid"), "w") as f:
    f.write(str(child.pid))
time.sleep(300)
'''


@check
def kept_cache():
    """--cache NAME points the game's cache drives z: and n: at
    build/play/cache/NAME (HALO2_PORT_DRIVE_Z and _N) and keeps them from
    run to run (a second run finds what the first left there), takes a
    lock no second live run can take (one a gone process left is taken
    over), gives it back after the run, makes nothing in a dry run, refuses
    a bad name, and --clean deletes the kept drives."""
    work = os.path.join(scratch(), "cache")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(QUICK_LINK)
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "maps"))
    play = os.path.join(work, "play")
    folder = os.path.join(play, "cache", "host")
    common = ["--tag", "t", "--seconds", "3", "--data", data, "--link", fake, "--out", play,
              "--port-out", os.path.join(work, "port-out"), "--cache", "host"]
    code, text = capture(["--name", "dry", "--dry-run"] + common)
    assert code == 0 and not os.path.exists(os.path.join(play, "cache")), "a dry run made the cache"
    env = line(text, "run environment: ")
    assert "HALO2_PORT_DRIVE_Z=%s" % os.path.join(folder, "z") in env, env
    assert "HALO2_PORT_DRIVE_N=%s" % os.path.join(folder, "n") in env, env
    assert json.loads(line(text, "settings: "))["cache"] == "host"
    for bad in ("a/b", "..", "x y", ""):
        try:
            run.main(["--name", "bad", "--dry-run", "--out", play, "--cache", bad])
            raise AssertionError("--cache %r was taken" % bad)
        except SystemExit:
            pass
    # the kept z: keeps the game's
    # preferences file with the map copies unless --forget-preferences, which
    # deletes that one file once the run holds the lock (never a map copy)
    prefs = os.path.join(folder, "z", run.CACHE_PREFERENCES)
    for n, cached, cached_z, more, note in (
            (1, [], [], [], None),
            (2, ["cache000.map"], ["cache001.map", "preferences.dat"], [], None),
            (3, ["cache000.map"], ["cache001.map"], ["--forget-preferences"], "deleted before the run (1 file)")):
        code, text = capture(["--name", "c%d" % n] + common + more)
        assert code == 0
        seen = json.load(open(os.path.join(work, "seen.json")))
        assert seen["cache"] == [os.path.join(folder, "z"), os.path.join(folder, "n")], seen
        assert seen["keeps"] == "1", "the game's start would copy the menu's map again"
        assert seen["cached"] == cached, (n, seen["cached"])
        assert seen["cached z"] == cached_z, (n, seen["cached z"])
        assert "the cache drives z: and n: kept in build/play/cache/host" in text
        assert ("the game's preferences file on z:" in text) == (note is not None), (n, text)
        assert note is None or "the game's preferences file on z: %s" % note in text, (n, text)
        assert os.path.exists(prefs), "the run's own preferences file is kept after it"
        assert not os.path.exists(folder + ".lock"), "the lock was not given back"
    # a dry run deletes nothing, and says what a run would do
    code, text = capture(["--name", "dry", "--dry-run", "--forget-preferences"] + common)
    assert code == 0 and os.path.exists(prefs), "a dry run deleted the preferences file"
    assert json.loads(line(text, "settings: "))["cache_preferences"] == "deleted before the run"
    code, text = capture(["--name", "dry", "--dry-run"] + common)
    assert json.loads(line(text, "settings: "))["cache_preferences"] == "kept"
    try:
        run.main(["--name", "dry", "--dry-run", "--out", play, "--forget-preferences"])
        raise AssertionError("--forget-preferences without --cache was taken")
    except SystemExit as e:
        assert "--forget-preferences goes with --cache" in str(e), e
    # the file's name in another letter case goes too; a folder of that name stays; no cache, nothing
    os.rename(prefs, os.path.join(folder, "z", "Preferences.DAT"))
    assert run.forget_preferences(folder) == 1 and os.listdir(os.path.join(folder, "z")) == ["cache001.map"]
    os.mkdir(prefs)
    assert run.forget_preferences(folder) == 0 and os.path.isdir(prefs)
    os.rmdir(prefs)
    assert run.forget_preferences(os.path.join(play, "cache", "none")) == 0
    with open(prefs, "w") as f:
        f.write("y")
    # --freeze-preferences: the first run that names it saves the
    # file as the run before left it, beside the drives' folders, and each
    # later one finds that file on z: again whatever the game wrote since
    # (the stand-in link writes "y" in every run); the map copies stay
    kept_file = os.path.join(folder, run.CACHE_PREFERENCES_KEPT)
    with open(prefs, "w") as f:
        f.write("first")
    for n, more, found, note in ((5, ["--freeze-preferences"], "first", "saved for later runs to begin from (5 bytes)"),
                                 (6, [], "y", None),
                                 (7, ["--freeze-preferences"], "first", "put back as an earlier run saved it (5 bytes)"),
                                 (8, ["--freeze-preferences"], "first", "put back as an earlier run saved it (5 bytes)")):
        code, text = capture(["--name", "c%d" % n] + common + more)
        assert code == 0
        seen = json.load(open(os.path.join(work, "seen.json")))
        assert seen["preferences"] == found, (n, seen["preferences"])
        assert seen["cached z"] == ["cache001.map", "preferences.dat"], (n, seen["cached z"])
        assert ("the game's preferences file on z:" in text) == (note is not None), (n, text)
        assert note is None or "the game's preferences file on z: %s: --freeze-preferences" % note in text, (n, text)
        assert "then deletes its map copies" not in text, (n, text)
        assert open(kept_file).read() == "first" and open(prefs).read() == "y", n
    # a dry run saves nothing and puts nothing back; the option needs --cache and excludes --forget-preferences
    os.unlink(kept_file)
    code, text = capture(["--name", "dry", "--dry-run", "--freeze-preferences"] + common)
    assert code == 0 and not os.path.exists(kept_file) and open(prefs).read() == "y", "a dry run froze the file"
    assert json.loads(line(text, "settings: "))["cache_preferences"] == "put back as saved, or saved now"
    for words, why in ((["--out", play, "--freeze-preferences"], "--freeze-preferences goes with --cache"),
                       (common + ["--freeze-preferences", "--forget-preferences"], "one or the other")):
        try:
            run.main(["--name", "dry", "--dry-run"] + words)
            raise AssertionError("%s was taken" % " ".join(words[-2:]))
        except SystemExit as e:
            assert why in str(e), e
    # no file yet: nothing saved; a saved file with z: empty is put back under the game's name; a link is not read
    os.unlink(prefs)
    assert run.freeze_preferences(folder) == ("none", 0) and not os.path.exists(kept_file)
    assert run.freeze_preferences(os.path.join(play, "cache", "none")) == ("none", 0)
    with open(kept_file, "w") as f:
        f.write("saved")
    assert run.freeze_preferences(folder) == ("put back", 5) and open(prefs).read() == "saved"
    os.rename(prefs, os.path.join(folder, "z", "Preferences.DAT"))
    with open(kept_file, "w") as f:
        f.write("again")
    assert run.freeze_preferences(folder) == ("put back", 5)
    assert sorted(os.listdir(os.path.join(folder, "z"))) == ["Preferences.DAT", "cache001.map"], \
        "the file in another letter case was not the one written"
    assert open(os.path.join(folder, "z", "Preferences.DAT")).read() == "again"
    os.rename(os.path.join(folder, "z", "Preferences.DAT"), prefs)
    os.unlink(kept_file)
    with open(prefs, "w") as f:
        f.write("y")
    # the lock: a live holder refuses, a gone one is taken over
    lock = run.cache_lock(folder)
    with open(os.path.join(lock, "pid"), "w") as f:
        f.write("%d\n" % os.getppid())
    try:
        run.cache_lock(folder)
        raise AssertionError("a cache held by a live process was taken")
    except SystemExit as e:
        assert "in use by process %d" % os.getppid() in str(e), e
    # a run refused for the lock leaves the holder's preferences file alone
    try:
        run.main(["--name", "c4", "--forget-preferences"] + common)
        raise AssertionError("a run took a cache held by a live process")
    except SystemExit as e:
        assert "in use by process %d" % os.getppid() in str(e), e
    assert os.path.exists(prefs), "a refused run deleted the holder's preferences file"
    gone = subprocess.Popen([sys.executable, "-c", "pass"])
    gone.wait()
    with open(os.path.join(lock, "pid"), "w") as f:
        f.write("%d\n" % gone.pid)
    assert run.cache_lock(folder) == lock
    run.cache_unlock(lock)
    assert not os.path.exists(lock)
    assert run.clean(play) >= 1 and not os.path.exists(os.path.join(play, "cache")), "--clean left the cache"
    assert os.path.exists(os.path.join(play, "c2", "report.txt")), "--clean took a report"


# added to FAKE_LINK for player_executable: what the run was given, and a
# run.log and standard output that name the executable and hold raw fault
# words, as link.py's do at a fault
XBE_LINK_TAIL = r'''
xbe = os.environ.get("HALO2_PORT_XBE")
with open(os.path.join(here, "xbe.json"), "w") as f:
    json.dump({"xbe": xbe}, f)
with open(os.path.join(out, "run.log"), "w") as f:
    f.write("image-run.elf, 3.9 s, exit 99\n# standard error\n")
    f.write("port example: could not read %s\n" % xbe)
    f.write("port link: signal 0x0000000b at 0x08714cb3, address 0x00000000\n")
    f.write("port link: registers eax 0x51515151 ecx 0x52525252\n")
    for w in range(5):
        f.write("port link: stack 0x%08x\n" % (0x41414141 + w))
    f.write("port link: frames by the frame pointers follow\n")
print("stand-in link: the run had %s" % xbe)
'''


@check
def kept_saves():
    # a run's saved games kept, and a copy of them in a later run's own root, with a stand-in for
    # link.py that writes one save file where the runtime would and deletes the drives it made itself
    out = os.path.join(scratch(), "saves-out")
    os.makedirs(out)
    fake = os.path.join(scratch(), "saves_link.py")
    with open(fake, "w") as f:
        f.write("import os, shutil, sys\n"
                "a = sys.argv; root = a[a.index('--port-root') + 1]\n"
                "u = os.path.join(root, 'u'); made = not os.path.isdir(u)\n"
                "os.makedirs(os.path.join(u, '00000001'), exist_ok=True)\n"
                "p = os.path.join(u, '00000001', 'made-up.bin')\n"
                "n = int(open(p).read()) if os.path.exists(p) else 0\n"
                "print('found', n)\n"
                "open(p, 'w').write(str(n + 1))\n"
                "if made: shutil.rmtree(u)\n")
    common = ["--no-data", "--seconds", "1", "--out", out, "--link", fake]
    kept = os.path.join(out, "saves", "first", "u", "00000001", "made-up.bin")
    capture(common + ["--name", "s1", "--tag", "saves-test-1", "--keep-saves", "first"])
    with open(kept) as f:
        assert f.read() == "1"
    assert not os.path.exists(os.path.join(out, "s1", "root"))
    for name in ("s2", "s3"):
        capture(common + ["--name", name, "--tag", "saves-test-1", "--saves-from", "first"])
        with open(os.path.join(out, name, "link.out")) as f:
            assert "found 1" in f.read(), name
        assert not os.path.exists(os.path.join(out, name, "root"))
    with open(kept) as f:
        assert f.read() == "1", "a run that begins from kept saves changed them"
    # with a kept cache its preferences are deleted first, so the profile list begins at its first entry
    prefs = os.path.join(out, "cache", "c", "z", "preferences.dat")
    os.makedirs(os.path.dirname(prefs))
    for more, there in ((["--saves-from", "first"], False), ([], True)):
        with open(prefs, "w") as f:
            f.write("made up")
        capture(common + ["--name", "s5", "--tag", "saves-test-1", "--cache", "c"] + more)
        assert os.path.exists(prefs) == there, more
    for bad in (["--saves-from", "none"], ["--saves-from", "../x"], ["--keep-saves", "a/b"]):
        try:
            capture(common + ["--name", "s4", "--tag", "saves-test-1"] + bad)
            raise AssertionError("taken: %s" % bad)
        except SystemExit:
            pass
    assert run.clean(out) and not os.path.exists(os.path.join(out, "saves"))


@check
def player_executable():
    """--xbe FILE hands the player's own executable to the run
    (HALO2_PORT_XBE, port/library's loader of the physics library's
    start-up values) and never names it: not in the dry run's lines, the
    settings, the report or the logs kept (link.py's own and the copies),
    where link.py's raw register and stack words at a fault are taken out
    too; --env cannot name it, a missing file is refused, and a run
    without --xbe gets no HALO2_PORT_XBE, even one from the environment."""
    work = os.path.join(scratch(), "xbe")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(QUICK_LINK + XBE_LINK_TAIL)
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "maps"))
    exe = os.path.join(work, "secret-folder", "player-executable.bin")
    os.makedirs(os.path.dirname(exe))
    with open(exe, "wb") as f:
        f.write(b"\0" * 16)       # a made-up file: the harness only passes its path on
    play = os.path.join(work, "play")
    port_out = os.path.join(work, "port-out")
    common = ["--tag", "t", "--seconds", "3", "--data", data, "--link", fake, "--out", play,
              "--port-out", port_out]
    code, text = capture(["--name", "dry", "--dry-run", "--xbe", exe] + common)
    assert code == 0
    assert "secret-folder" not in text, "the dry run named the executable"
    assert "%s=%s" % (run.XBE_SETTING, run.XBE_SHOWN) in line(text, "run environment: ")
    assert json.loads(line(text, "settings: "))["xbe"] is True
    for bad in (["--env", "%s=%s" % (run.XBE_SETTING, exe)], ["--xbe", exe + ".gone"]):
        try:
            run.main(["--name", "bad", "--out", play, "--link", fake, "--port-out", port_out] + bad)
            raise AssertionError("%s was taken" % bad)
        except SystemExit:
            pass
    code, text = capture(["--name", "x", "--xbe", exe] + common)
    assert code == 0
    assert json.load(open(os.path.join(work, "xbe.json")))["xbe"] == exe, "the run did not get the executable"
    assert "secret-folder" not in text
    run_dir = os.path.join(play, "x")
    kept = [os.path.join(run_dir, n) for n in os.listdir(run_dir) if os.path.isfile(os.path.join(run_dir, n))]
    kept += [os.path.join(port_out, "t", n) for n in ("run.log", "run.txt")]
    for p in kept:
        body = open(p, errors="replace").read()
        assert "secret-folder" not in body, "%s names the executable" % os.path.basename(p)
        assert "0x41414141" not in body and "0x51515151" not in body, "%s keeps raw words" % os.path.basename(p)
    log = open(os.path.join(run_dir, "run.log")).read()
    assert "port play: 6 lines of raw register and stack words taken out" in log, log
    assert "could not read %s" % run.XBE_SHOWN in log and "frames by the frame pointers follow" in log
    assert "the player's executable named" in open(os.path.join(run_dir, "report.txt")).read()
    assert "player-executable" not in open(os.path.join(run_dir, "settings.json")).read()
    # without --xbe: nothing named, the raw words stay, a stray setting is not passed on
    os.environ[run.XBE_SETTING] = exe
    try:
        code, text = capture(["--name", "y", "--xbe", ""] + common)
    finally:
        del os.environ[run.XBE_SETTING]
    assert code == 0 and json.load(open(os.path.join(work, "xbe.json")))["xbe"] is None
    assert "0x41414141" in open(os.path.join(play, "y", "run.log")).read()
    assert "the player's executable" not in open(os.path.join(play, "y", "report.txt")).read()
    assert run.hide_executable(os.path.join(play, "y", "run.log"), None) == 0
    ns = argparse.Namespace(data=None, graphics="vulkan", env=[], keep_display=False, xbe=None)
    os.environ[run.XBE_SETTING] = exe
    try:
        assert run.XBE_SETTING not in run.run_environment(ns)
    finally:
        del os.environ[run.XBE_SETTING]


BIND_LINK_TAIL = r'''
with open(os.path.join(out, "run.log"), "w") as f:
    f.write("image-run.elf, 3.0 s, exit 0\n# standard error\n")
    f.write("port online: ERROR: cannot bind the game's port 6000 (in use)\n")
'''


@check
def bind_failure_line():
    """A run whose standard error has
    port/online's bind-failure line is a failed run: run.py exits 1 and the
    report says so on its own line, also when written again; a run without
    the line exits 0, and a bind-failure line an earlier run on the tag
    left (run-stderr.txt older than the run) does not count."""
    work = os.path.join(scratch(), "bind")
    os.makedirs(work)
    fake, plain = os.path.join(work, "link.py"), os.path.join(work, "plain.py")
    with open(fake, "w") as f:
        f.write(QUICK_LINK + BIND_LINK_TAIL)
    with open(plain, "w") as f:
        f.write(QUICK_LINK)
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "maps"))
    play, port_out = os.path.join(work, "play"), os.path.join(work, "port-out")
    common = ["--tag", "t", "--seconds", "3", "--data", data, "--out", play, "--port-out", port_out]
    code, text = capture(["--name", "b", "--link", fake] + common)
    assert code == 1, code
    assert "run.py: the run failed: the game's port could not be bound" in text
    report = open(os.path.join(play, "b", "report.txt")).read()
    assert "failed: the game's port could not be bound: port online: ERROR: cannot bind" in report
    assert json.load(open(os.path.join(play, "b", "report.json")))["summary"]["failed"].startswith(run.BIND_FAILURE)
    code, text = capture(["--name", "b", "--report-only", "--link", fake] + common)
    assert code == 1 and "failed: the game's port could not be bound" in text
    stale = os.path.join(port_out, "t", "run-stderr.txt")
    with open(stale, "w") as f:
        f.write(run.BIND_FAILURE + " 6000\n")
    os.utime(stale, (time.time() - 600, time.time() - 600))
    code, text = capture(["--name", "c", "--link", plain] + common)
    assert code == 0 and "failed:" not in text, text[-400:]
    assert "failed" not in json.load(open(os.path.join(play, "c", "report.json")))["summary"]


@check
def harness_stopped():
    """run.py stopped from outside (SIGTERM) stops link.py and the run it
    started, and deletes the scratch root with the drive folders in it."""
    import signal
    import time
    work = os.path.join(scratch(), "stopped")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(HANGING_LINK)
    out = os.path.join(work, "play")
    proc = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), "--name", "s", "--tag", "s",
                             "--no-data", "--seconds", "300", "--link", fake, "--out", out,
                             "--port-out", os.path.join(work, "port-out")], stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)
    pid_file = os.path.join(work, "child.pid")
    for _ in range(200):
        if os.path.exists(pid_file) and os.path.getsize(pid_file):
            break
        time.sleep(0.05)
    child = int(open(pid_file).read())
    assert os.path.isdir(os.path.join(out, "s", "root", "z"))
    proc.send_signal(signal.SIGTERM)
    proc.wait(60)
    for _ in range(100):
        try:
            os.kill(child, 0)
        except ProcessLookupError:
            break
        time.sleep(0.05)
    else:
        os.kill(child, signal.SIGKILL)
        raise AssertionError("the run's child outlived the stopped harness")
    assert not os.path.exists(os.path.join(out, "s", "root")), "the scratch root was left"


@check
def run_locks():
    """While a run goes, a second run with
    its --name or its --tag is refused before anything is built or
    written (two runs of one tag share link.py's folder, two of one name
    the run's folder and scratch root); --clean leaves the live run's
    scratch root; the locks are given back when the run is stopped; a
    lock a gone process left is taken over; a dry run takes none."""
    import signal
    import time
    work = os.path.join(scratch(), "locks")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write(HANGING_LINK)
    out = os.path.join(work, "play")
    port_out = os.path.join(work, "port-out")
    common = ["--no-data", "--seconds", "300", "--link", fake, "--out", out, "--port-out", port_out]
    code, _ = capture(["--name", "dry", "--tag", "tg", "--dry-run"] + common)
    assert code == 0 and not os.path.exists(os.path.join(out, run.LOCKS)), "a dry run took a lock"
    proc = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), "--name", "first", "--tag", "tg"] +
                            common, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    pid_file = os.path.join(work, "child.pid")
    try:
        for _ in range(200):
            if os.path.exists(pid_file) and os.path.getsize(pid_file):
                break
            time.sleep(0.05)
        child = int(open(pid_file).read())
        name_lock, tag_lock = run.run_lock_paths(out, "first", "tg")
        assert run.lock_holder(name_lock) == proc.pid and run.lock_holder(tag_lock) == proc.pid
        for argv, words in ((["--name", "first", "--tag", "other"], "--name first is in use by process %d"),
                            (["--name", "second", "--tag", "tg"], "--tag tg is in use by process %d")):
            try:
                run.main(argv + common)
                raise AssertionError("a second run was taken: %s" % argv)
            except SystemExit as e:
                assert words % proc.pid in str(e), e
        assert not os.path.exists(os.path.join(out, "second")), "the refused run wrote its folder"
        assert not os.path.exists(run.run_lock_paths(out, "second", "tg")[0]), "the refused run kept its name lock"
        assert os.path.getsize(pid_file) and int(open(pid_file).read()) == child, "the refused run started link.py"
        run.clean(out)
        assert os.path.isdir(os.path.join(out, "first", "root")), "--clean took a live run's scratch root"
    finally:
        proc.send_signal(signal.SIGTERM)
        proc.wait(60)
    for _ in range(100):
        try:
            os.kill(child, 0)
        except ProcessLookupError:
            break
        time.sleep(0.05)
    assert not os.path.exists(name_lock) and not os.path.exists(tag_lock), "the locks were not given back"
    gone = subprocess.Popen([sys.executable, "-c", "pass"])
    gone.wait()
    os.makedirs(tag_lock)
    with open(os.path.join(tag_lock, "pid"), "w") as f:
        f.write("%d\n" % gone.pid)
    held = run.run_locks(out, "third", "tg")
    assert held == list(run.run_lock_paths(out, "third", "tg")), held
    for lock in held:
        run.cache_unlock(lock)
    assert not os.listdir(os.path.join(out, run.LOCKS)), os.listdir(os.path.join(out, run.LOCKS))


@check
def time_per_frame():
    """The time per frame from link.py's samples: the window's frames from
    progress.tsv, each group's share of the main thread's samples and its
    milliseconds per frame, the game's call into the port, stale return
    addresses ('?') left out, and the frame loop named once."""
    key = "calls (innermost first; ? a return address that may be stale)"
    loop = " <- render_draw_game_views+0x2a3 (src/a.cpp) <- main_loop_run_frame+0x31d (src/b.cpp) <- main+0x28 (port/link/start.cpp)"
    flush = ("port_vk_flush+0x13 (port/graphics/graphics_vulkan.c) <- c_text_widget::v4+0x1a8 (src/c.cpp)" + loop)
    draw = ("_D3DDevice_DrawIndexedVertices@12+0x2d (port/graphics/graphics_draw.c) <- "
            "geometry_part_draw_triangles+0x2cd (src/d.cpp) <- old_function+0x10 (src/e.cpp)? <- render_player_view+0x1 (src/d.cpp)"
            + loop)
    game = "render_player_view+0x40 (src/d.cpp)" + loop
    samples = []
    for i in range(40):
        t = 10 + i * 0.5
        chain, at, doing = ((flush, "0xecdce1ec (outside the image's code)", "waiting (a futex)") if i % 4 < 2 else
                            (draw, "port_stream_draw+0x4 (port/graphics/graphics_draw.c)", "running (stopped)")
                            if i % 4 == 2 else (game, "function_9+0x1 (src/d.cpp)", "running (stopped)"))
        samples.append({"seconds": "%.2f" % t, "thread": "100 (main)", "doing": doing, "at": at, key: chain})
        samples.append({"seconds": "%.2f" % t, "thread": "101", "doing": "waiting (a futex)", "at": "", key: ""})
    progress = [{"seconds": "0.00", "frames presented": "0"}, {"seconds": "10.00", "frames presented": "100"},
                {"seconds": "29.50", "frames presented": "139"}, {"seconds": "40.00", "frames presented": "150"}]
    ft = run.frame_time(samples, progress, 10.0, 29.5)
    assert ft["frames"] == 39 and ft["samples"] == 40 and abs(ft["ms per frame"] - 500.0) < 0.1, ft
    assert ft["in every sample"] == ["main_loop_run_frame", "render_draw_game_views"], ft["in every sample"]
    calls = dict((t["name"], (t["share"], t["ms per frame"])) for t in ft["game call into the port"])
    assert calls["c_text_widget::v4+0x1a8 -> port_vk_flush"] == (50.0, 250.0), calls
    assert calls["geometry_part_draw_triangles+0x2cd -> _D3DDevice_DrawIndexedVertices@12"] == (25.0, 125.0), calls
    assert calls["function_9+0x1 itself (game code)"] == (25.0, 125.0), calls
    under = dict((t["name"], t["share"]) for t in ft["under game function"])
    assert under["render_player_view"] == 50.0 and "old_function" not in under, under
    doing = dict((t["name"], t["share"]) for t in ft["doing"])
    assert doing == {"waiting": 50.0, "running": 50.0}, doing
    text = "\n".join(run.frame_time_text(ft))
    assert "39 frames in 19.5 s" in text and "250.0 ms  c_text_widget::v4+0x1a8 -> port_vk_flush" in text, text
    assert run.frame_time(samples, progress, 50.0) is None, "a window with no sample gives nothing"
    # the device's work per frame from two kept frames' notes
    work = tempfile.mkdtemp(prefix="notes-", dir=scratch())
    try:
        notes = []
        for second, frame, draws, copies in ((5.0, 90, 100, 3), (12.0, 100, 600, 3), (20.0, 104, 2600, 7),
                                             (30.0, 110, 9000, 9)):
            path = os.path.join(work, "frame-%06d.bmp.txt" % frame)
            with open(path, "w") as f:
                f.write("backend\tvulkan: a device\nframe\t%d\nsize\t640 x 480\ndraws\t%d\ncopies\t%d\n"
                        "still\t5\nmixed\t1, 2\n" % (frame, draws, copies))
            notes.append((second, path))
        w = run.work_per_frame(notes, 10.0, 25.0)
        assert (w["from frame"], w["to frame"], w["frames"]) == (100, 104, 4), w
        assert w["counters"] == [{"name": "draws", "per frame": 500.0}, {"name": "copies", "per frame": 1.0}], w
        assert run.work_per_frame(notes, 25.0, 40.0) is None, "one note gives no difference"
    finally:
        shutil.rmtree(work)


@check
def sampler_stops():
    """How long link.py's sampler held the game still: its number, sum, middle, longest and share from run.txt's summary words,
    nothing for a run without a sampler or one that was only read as it went, the report's line; and the driver's words for
    the half minute since its last status line."""
    note = ("image-run.elf linked, 1 bytes; the run was still going after 100 s; 802 samples every 0.12 s (samples.tsv), the "
            "run stopped 800 times to read them (25.50 s in all, half of the stops under 31 ms, the longest 3780 ms); x")
    want = {"samples": 802, "stops": 800, "seconds": 25.5, "middle": 0.031, "longest": 3.78, "share": 25.5}
    assert run.sampler_stops(note, 100.0) == want, run.sampler_stops(note, 100.0)
    assert run.sampler_stops(note, None)["share"] is None
    for none in ("", "the run ended; no samples", "802 samples every 0.12 s (samples.tsv), the run stopped 0 times to read them; x",
                 "802 samples every 0.12 s (samples.tsv), read while the run went (it is never stopped, so one sample's values)"):
        assert run.sampler_stops(none, 100.0) is None, none
    folder = os.path.join(scratch(), "stops")
    os.makedirs(folder)
    with open(os.path.join(folder, "run.txt"), "w") as f:
        f.write(note + "\nended\tlimit\tthe time limit\n")
    with open(os.path.join(folder, "progress.tsv"), "w") as f:
        f.write("seconds\tframes presented\n0.0\t0\n50.0\t40\n")
    summary = run.summarise(folder, run.MapLetters(os.path.join(folder, "key.tsv")))
    assert summary["sampler"] == dict(want, share=51.0), summary["sampler"]
    settings = {"name": "n", "script": "s", "seconds": 1, "graphics": "vulkan", "port_opt": "3", "data": False, "stand_ins": [],
                "defines": [], "trace": False}
    text = run.report_text(settings, summary, [])
    assert "held still by the sampler: 800 stops, 25.5 s in all, 51.0% of the run, half of them under 31 ms, the longest 3.78 s" in text, text
    summary.pop("sampler")
    assert "held still" not in run.report_text(settings, summary, [])
    d = load_drive().Driver([].extend, lambda: "", lambda text: None)
    assert d.held_still() == ""

    class Held:
        held = []
    d.sampler = Held()
    assert d.held_still() == ""
    Held.held = [0.03, 0.05, 1.5]
    assert d.held_still() == "; held still by 3 samples for 1.58 s, the longest 1.50"
    assert d.held_still() == ""
    Held.held = Held.held + [0.02]
    assert d.held_still() == "; held still by 1 samples for 0.02 s, the longest 0.02"
    d.s.pop("held_told")                # (as a level's beginning does: not the whole run's sum over again)
    assert d.held_still() == ""


@check
def readme_is_a_document():
    """README.md says what is true now to a reader who has never seen the project: 900 lines at most, no line far wider than the
    rest outside its tables, no round, lane or run letter (nor a round or lane in the folder's other files), every file of the
    folder named, and the sections that the kept
    scripts and other folders' files name are there."""
    text = open(os.path.join(HERE, "README.md")).read()
    lines = text.split("\n")
    assert len(lines) <= 900, "%d lines" % len(lines)
    wide = [l for l in lines if len(l) > 100 and not l.startswith("|")]
    assert not wide, wide[:3]
    found = re.findall(r"(?i)\b(?:rounds? \d+|lanes? \d+|runs? [a-z] (?:and|was|had|came|did)\b|run [b-z]\b)", text)
    assert not found, found[:5]
    for name in ["drive.py", "later.py", "run.py", "ways.py", "test.py"] + ["scripts/" + n for n in os.listdir(os.path.join(HERE, "scripts"))]:
        dated = re.findall(r"(?i)\brounds? [1-9]\d\d|\blanes? [1-9]\d?\b|\b[Rr]uns? [b-z]\b", open(os.path.join(HERE, name)).read())
        assert not dated, (name, dated[:5])
    for name in os.listdir(os.path.join(HERE, "scripts")):
        stem = name[:-4]
        assert stem in text or stem.endswith("-slow") and stem[:-5] in text, "%s is not in README.md" % name
    heads = [l.lstrip("#").strip() for l in lines if l.startswith("#")] + re.findall(r"\*\*([^*]+?)\.?\*\*", text)
    cited = set()
    for folder, _, files in os.walk(os.path.join(ROOT, "port")):
        for name in files:
            if folder.startswith(os.path.join(HERE, "scripts")):
                told = re.sub(r"\n# ?", " ", open(os.path.join(folder, name)).read())
                cited.update(re.findall(r'README\.md,\s+"([^"]+)"', told))
    assert len(cited) >= 4, cited
    missing = [c for c in sorted(cited) if not any(h.startswith(c) for h in heads)]
    assert not missing, "sections that a script names and README.md does not have: %s" % missing


@check
def held_frames_and_pace():
    """Each press's frames while held, from progress.tsv's count
    of frames presented (several frames between two rows at that row's
    second), with the pace around it; a button's down is paired with its
    own up, a stick push with that stick's centring, a step with no up or
    no run second is left out, and the report prints the section."""
    progress = [{"seconds": "%.2f" % t, "frames presented": str(n)} for t, n in (
        (0.0, 0), (98.0, 1), (100.5, 2), (101.5, 3), (103.5, 4), (104.5, 5), (106.0, 7), (108.0, 8),
        (110.0, 8), (112.0, 9))]
    assert run.frame_instants(progress) == [98.0, 100.5, 101.5, 103.5, 104.5, 106.0, 106.0, 108.0, 112.0]
    pad = [{"line": 3, "what": "dpad-up down", "run second": 100.0, "note": "main menu: up one"},
           {"line": 4, "what": "left stick 0.00 -1.00", "run second": 101.0, "note": "the list: down"},
           {"line": 3, "what": "dpad-up up", "run second": 103.0, "note": "main menu: up one"},
           {"line": 5, "what": "left stick 0.00 0.00", "run second": 101.2, "note": "the list: back"},
           {"line": 6, "what": "a-button down", "run second": 105.0, "note": "A"},
           {"line": 6, "what": "a-button up", "run second": None, "note": "A"},
           {"line": 7, "what": "b-button down", "run second": 109.0, "note": "never let go"},
           {"what": "the script ended"}]
    for p in pad:
        if "line" in p:
            p["script second"] = (p["run second"] or 105.0) - 0.1
    held = run.held_frames(pad, progress, around=5.0)
    assert [(h["line"], h["press"], h["frames"]) for h in held] == [
        (3, "dpad-up", 2), (4, "left stick 0.00 -1.00", 0)], held
    d = held[0]
    # instants from 95 to 108 s: 98, 100.5, 101.5, 103.5, 104.5, 106, 106, 108
    assert (d["from"], d["to"], d["longest gap"], d["shortest two"]) == (100.0, 103.0, 2.5, 1.5), d
    assert d["median gap"] == 1.5, d
    text = "\n".join(run.held_text(held))
    assert "line 3   dpad-up" in text and "2 frames; pace 1.50 / 2.50 / 1.50  main menu: up one" in text, text
    summary = {"gamepad": pad, "held": held}
    settings = {"name": "x", "script": "s", "seconds": 1, "graphics": "vulkan", "port_opt": 3, "data": "",
                "stand_ins": [], "defines": [], "trace": False}
    assert "presses and the frames presented while each was held" in run.report_text(settings, summary, [])
    assert run.held_frames(pad, []) == [
        dict(h, **{"frames": 0, "median gap": None, "longest gap": None, "shortest two": None}) for h in held]


@check
def frames_counts_and_png():
    work = tempfile.mkdtemp(prefix="frames-", dir=scratch())
    try:
        path = os.path.join(work, "f.bmp")
        write_bmp(path, 4, 3, lambda x, y: (255, 0, 0) if (x, y) == (0, 0) else (0, 0, 0))
        n = run.frame_numbers(path)
        assert n["lit"] == 1 and n["colours"] == 2 and n["pixels"] == 12
        width, height, rows = run.bmp_pixels(path)
        assert (width, height) == (4, 3) and rows[0][:4] == bytes((0, 0, 255, 255)), "the top row comes first"
        run.bmp_to_png(path, path + ".png")
        data = open(path + ".png", "rb").read()
        idat = data[data.index(b"IDAT") + 4:]
        raw = zlib.decompress(idat[:struct.unpack(">I", data[data.index(b"IDAT") - 4:data.index(b"IDAT")])[0]])
        assert raw[:4] == bytes((0, 255, 0, 0)), "the PNG's first pixel is the top left, red"
        same = os.path.join(work, "g.bmp")
        shutil.copyfile(path, same)
        assert run.frame_numbers(same)["crc"] == n["crc"]
        with open(path + ".bad", "wb") as f:
            f.write(b"not a picture")
        try:
            run.bmp_pixels(path + ".bad")
            raise AssertionError("a file that is no picture was read")
        except ValueError:
            pass
    finally:
        shutil.rmtree(work)


@check
def map_letters_text():
    work = tempfile.mkdtemp(prefix="letters-", dir=scratch())
    try:
        letters = run.MapLetters(os.path.join(work, "k.tsv"))
        assert letters.letter("maps/one.map") == "map A"
        assert letters.text("read two.map and ONE.MAP") == "read [map B] and [map A]"
        assert letters.text("copied to cache001.map") == "copied to cache001.map"
        assert letters.path_of("cache002.map", "n") == "cache002.map"
        assert letters.path_of("maps/two.map", "d:") == "maps/[map B]"
        for i in range(30):
            letters.letter("m%d.map" % i)
        assert letters.letter("m29.map") == "map AF"
        again = run.MapLetters(os.path.join(work, "k.tsv"))
        assert again.letter("maps/two.map") == "map B"
        assert [run.letter_label(n) for n in (0, 25, 26, 31, 701, 702)] == ["A", "Z", "AA", "AF", "ZZ", "AAA"]
        assert all(run.label_index(run.letter_label(n)) == n for n in range(800))
        assert run.label_index("a") == run.label_index("") == run.label_index("A1") == -1
    finally:
        shutil.rmtree(work)


LETTERS_CHILD = r"""
import json, os, random, sys, time
sys.dont_write_bytecode = True
sys.path.insert(0, sys.argv[1])
import run
key, go, seed = sys.argv[2], sys.argv[3], int(sys.argv[4])
names = ["map%02d.map" % i for i in range(int(sys.argv[5]))]
random.Random(seed).shuffle(names)
while not os.path.exists(go):
    time.sleep(0.001)
letters = run.MapLetters(key)
print(json.dumps(dict((n, letters.letter("maps/" + n)) for n in names)))
"""


@check
def map_letters_side_by_side():
    """Runs side by side share build/play's key (two copies of a system link
    game start together and letter the same maps at once): eight processes
    letter the same 40 names in eight orders at the same moment, and the
    key ends with each name once, each letter once, and every process's
    letter for a name the key's. A key from before (a name written twice
    with two letters) keeps the first, the next letter follows the last in
    use, and a lock left by a killed run is taken over."""
    work = tempfile.mkdtemp(prefix="letters2-", dir=scratch())
    try:
        key = os.path.join(work, "k.tsv")
        go = os.path.join(work, "go")
        count = 40
        procs = [subprocess.Popen([sys.executable, "-c", LETTERS_CHILD, HERE, key, go, str(seed), str(count)],
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
                 for seed in range(8)]
        open(go, "w").close()
        views = []
        for p in procs:
            out, err = p.communicate(timeout=120)
            assert p.returncode == 0, err
            views.append(json.loads(out))
        rows = [line.rstrip("\n").split("\t") for line in open(key)]
        assert len(rows) == count, "%d lines in the key for %d maps" % (len(rows), count)
        assert sorted(r[0] for r in rows) == sorted(run.letter_label(i) for i in range(count)), "a letter given twice"
        assert len(set(r[1] for r in rows)) == count, "a map lettered twice"
        file_key = dict((r[1], "map " + r[0]) for r in rows)
        for view in views:
            assert view == file_key, "a run's letters differ from the key's"
        assert not os.path.exists(key + ".lock"), "the lock was left behind"

        old = os.path.join(work, "old.tsv")
        with open(old, "w") as f:
            f.write("A\tone.map\nB\ttwo.map\nC\tone.map\n")
        letters = run.MapLetters(old)
        assert letters.letter("ONE.MAP") == "map A"
        assert letters.letter("three.map") == "map D", "the next letter follows the last one in the file"

        os.mkdir(old + ".lock")
        past = time.time() - run.LETTERS_LOCK_STALE - 5
        os.utime(old + ".lock", (past, past))
        assert run.MapLetters(old).letter("four.map") == "map E"
        assert not os.path.exists(old + ".lock")
    finally:
        shutil.rmtree(work)


# ---------------------------------------------------------------- the driver

def load_drive():
    import importlib.util
    spec = importlib.util.spec_from_file_location("play_drive_test", os.path.join(HERE, "drive.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class ToyWorld:
    """A made-up world for drive.py, with no game: a point that walks by the move stick's lines of a
    followed script (seconds, +seconds, +Nt and level5 mark, as the runtime reads them, at 27 ticks a
    second), walls it slides along and floors at three heights. First a second level (7 trigger volumes)
    whose device box (volume 5) is in front of a console wall, then, once the driver has given back its held
    lines and they have run, the next level (52 volumes): an opening scene, the play from tick 2, and boxes
    for the waits in drive.GOALS, a device that reads 0, and script globals 21 and 37 set and cleared after
    the unit's first time in volume 12."""

    RATE = 27

    def __init__(self, drive, path, start=780.0):
        self.d, self.path, self.sec, self.T = drive, path, start, 0
        self.start = start
        self.read_to, self.queue, self.last_due = 0, [], 0
        self.stick, self.look, self.yaw = (0.0, 0.0), 0.0, 0.0
        self.look_up, self.pitch = 0.0, 0.0
        self.level, self.level_T = 2, 0
        self.pos = [-2.0, 0.0, 0.0]
        self.given_back_T = None
        self.inside5_at_give_back = self.inside0_at_give_back = self.inside3_at_give_back = None
        self.lift_up, self.in0_since = False, None
        self.in12 = None
        self.in13_early = 0
        self.mark_lines = []
        self.made_line = None

    # the script
    def read_lines(self):
        with open(self.path) as f:
            lines = f.read().split("\n")[:-1]
        new = lines[self.read_to:]
        first_read = self.read_to > 0
        self.read_to = len(lines)
        due = self.T if first_read else 0
        for k, raw in enumerate(new):
            l = raw.split("#")[0].strip()
            if not l:
                continue
            number = self.read_to - len(new) + k + 1
            w = l.split()
            if w[0] == "level5":
                self.mark_lines.append(len(self.queue))
                self.queue.append(["mark", None, w, number])
                continue
            if re.match(r"^\d+(\.\d+)?$", w[0]):
                due = max(0, int((float(w[0]) - self.start) * self.RATE))
            elif w[0].endswith("t"):
                due += int(w[0][1:-1])
            else:
                due += int(float(w[0][1:]) * self.RATE)
            self.queue.append(["at", due, w[1:], number])

    def step_queue(self):
        while self.queue:
            kind, due, w, number = self.queue[0]
            if kind == "mark":
                if self.level != 5 or self.T < self.play_T:
                    return
                self.queue.pop(0)
                # the lines after the mark count from it
                base = self.T
                for q in self.queue:
                    if q[0] == "at" and q[1] is not None:
                        q[1] = q[1] - self.mark_base + base
                continue
            if due > self.T:
                return
            self.queue.pop(0)
            self.made_line = max(self.made_line or 0, number)
            if w[0] == "stick" and w[1] == "left":
                self.stick = (float(w[2]), float(w[3]))
            if w[0] == "stick" and w[1] == "right":
                self.look, self.look_up = float(w[2]), float(w[3])

    # the places
    def walls(self):
        if self.level == 2:
            return [(0.1, -10, 3, 10)]                          # the console's face at x 0.1
        return [(14, -2, 15, 9.5), (9, -3, 15, -2), (14, 12, 22, 13), (-5, 13, 30, 14), (20, 6, 21, 12)]

    def height(self, x, y):
        if self.level == 2:
            # the lift: volume 0's floor, and the floor above it to volume 3, at 4 once it is up
            return 4.0 if self.lift_up and -6.0 <= x <= -1.5 and 4.0 <= y <= 5.5 else 0.0
        if 16 < x <= 19 and 0 <= y <= 5:
            return -2.0
        if 19 < x <= 23 and 0 <= y <= 5:
            return -2.0 - (x - 19) / 2.0
        return -4.0 if x > 16 and y < 12 else -2.0 if x > 4 else 0.0

    def blocked(self, x, y):
        return any(a <= x <= c and b <= y <= d for a, b, c, d in self.walls()) or \
            self.height(x, y) - self.pos[2] > 0.3

    BOXES5 = {27: ((5, -1, -3), (6, 4, 4)), 28: ((9, 1, -3), (5, 6, 2)), 12: ((18, -5, -5), (12, 16, 4.2)),
              13: ((25, -4, -4.5), (4, 4, 1.5)), 7: ((16.5, 1, -2.5), (2, 3, 1.4)), 8: ((6, 0, -2.5), (2, 0.8, 1.3)),
              9: ((16.5, -7, -5), (3, 3, 3)), 10: ((17, -11, -5), (3, 2, 3)), 0: ((22, -14, -5), (5, 4, 3)),
              15: ((23.5, -13, -5), (2, 2, 3)),
              45: ((27, -16, -5), (2, 2, 3)), 16: ((26, -19, -5), (3, 3, 3)), 46: ((29, -21, -5), (2, 2, 3)),
              2: ((22, -21, -5), (3, 3, 3)),
              43: ((19.5, -24, -5), (2, 2, 3)), 42: ((17, -23.5, -5), (2, 2, 3)), 17: ((20, -27, -5), (2, 2, 3)),
              41: ((23, -28, -5), (2, 2, 3)), 40: ((26, -27, -5), (2, 2, 3)), 39: ((26, -31, -5), (2, 2, 3)),
              18: ((22, -32, -5), (2, 2, 3)), 24: ((19, -32, -5), (2, 2, 3)), 19: ((19, -35, -5), (2, 2, 3)),
              20: ((22, -35, -5), (2, 2, 3)), 32: ((25, -35, -5), (2, 2, 3)), 34: ((25, -38, -5), (2, 2, 3)),
              35: ((22, -38, -5), (2, 2, 3)), 4: ((18, -41, -5), (3, 3, 3)),
              29: ((22, -42, -5), (2, 2, 3)), 21: ((25, -42, -5), (2, 2, 3)), 31: ((28, -42, -5), (3, 3, 3)),
              26: ((28, -46, -5), (2, 2, 3)), 22: ((25, -46, -5), (2, 2, 3))}
    BOXES2 = {5: ((-0.62, -3.2, -0.5), (0.72, 0.72, 2.0)), 0: ((-3.0, 4.0, -0.5), (1.5, 1.5, 2.0)),
              3: ((-5.5, 4.0, 3.5), (1.5, 1.5, 1.5))}

    def inside(self, n):
        boxes = self.BOXES2 if self.level == 2 else self.BOXES5
        if n not in boxes:
            return False
        (cx, cy, cz), (ex, ey, ez) = boxes[n]
        x, y, z = self.pos
        return cx <= x <= cx + ex and cy <= y <= cy + ey and cz <= z <= cz + ez

    def reads(self):
        d = self.d
        boxes = self.BOXES2 if self.level == 2 else self.BOXES5
        flat = math.cos(self.pitch)
        r = {d.PLACE: struct.pack("<3f", *self.pos),
             d.FACING: struct.pack("<3f", flat * math.cos(self.yaw), flat * math.sin(self.yaw), math.sin(self.pitch)),
             d.VOLUMES: 7 if self.level == 2 else 52, d.DEVICE_VALUE: struct.pack("<2f", 0.0, 0.0),
             d.VITALITY: struct.pack("<4f", 1.0, 1.0, 1.0, 1.0)}
        for n, (corner, ext) in boxes.items():
            for field, v in zip(d.BOX_FIELDS, ((1, 0, 0), (0, 0, 1), corner, ext)):
                r[d.box_spec(n, field)] = struct.pack("<3f", *v)
        if self.level == 5:
            g21 = self.in12 is not None and self.T >= self.in12 + 200
            g37 = 0 if self.in12 is not None and self.T >= self.in12 + 800 else 1
            r[d.global_spec(21)], r[d.global_spec(37)] = int(g21), g37
            if self.inside(13) and g37:
                self.in13_early += 1
        return r

    def game_time(self):
        if self.level == 2:
            return 3000 + self.T
        if self.T < self.play_T:
            return 1 + self.T - self.level_T
        return 2 + self.T - self.play_T

    def run(self, driver, samples):
        for _ in range(samples):
            self.sec += 1.0
            driver.made_line = self.made_line
            driver.sample(self.sec, self.game_time(), self.reads(), (self.game_time(), []))
            self.read_lines()
            for _ in range(self.RATE):
                self.T += 1
                self.step_queue()
                self.yaw -= math.radians(5.0 * self.look)       # (the look stick: 5 degrees a tick)
                self.pitch = max(-1.48, min(1.48, self.pitch + math.radians(5.0 * self.look_up)))
                ahead, side = self.stick[1] * 0.066, -self.stick[0] * 0.066
                vx = ahead * math.cos(self.yaw) - side * math.sin(self.yaw)
                vy = ahead * math.sin(self.yaw) + side * math.cos(self.yaw)
                nx, ny = self.pos[0] + vx, self.pos[1] + vy
                if not self.blocked(nx, ny):
                    self.pos[0], self.pos[1] = nx, ny
                elif not self.blocked(nx, self.pos[1]):
                    self.pos[0] = nx
                elif not self.blocked(self.pos[0], ny):
                    self.pos[1] = ny
                self.pos[2] = self.height(self.pos[0], self.pos[1])
                if self.level == 2 and not self.lift_up and self.inside(0) and \
                        driver.s.get("l2", {}).get("phase") in ("wait3", "walk3"):
                    self.in0_since = self.in0_since or self.T
                    if self.T >= self.in0_since + 60:
                        self.lift_up = True
                        self.pos[2] = self.height(self.pos[0], self.pos[1])
                if self.level == 5 and self.inside(12) and self.in12 is None:
                    self.in12 = self.T
            phase = driver.s.get("l2", {}).get("phase")
            if self.level == 2 and phase == "wait0" and self.inside5_at_give_back is None:
                self.inside5_at_give_back = self.inside(5)
            if self.level == 2 and phase == "wait3" and self.inside0_at_give_back is None:
                self.inside0_at_give_back = self.inside(0)
            if self.level == 2 and self.given_back_T is None and not driver.held and phase == "done":
                self.given_back_T = self.T
                self.inside3_at_give_back = self.inside(3)
            if self.level == 2 and self.given_back_T is not None and self.T > self.given_back_T + 400:
                # the level ends; the next one's opening, then its play
                self.level, self.level_T, self.play_T = 5, self.T, self.T + 5 * self.RATE
                self.pos, self.stick = [0.0, 0.0, 0.0], (0.0, 0.0)
                self.mark_base = self.queue[self.mark_lines[0] if self.mark_lines else 0][1] or 0 \
                    if self.queue else 0
            s = driver.s
            if s.get("goal") is not None and self.d.GOALS[s["goal"]] == "last":
                return True
        return False


@check
def harness_link_makes_no_run():
    """link.py ends with no run made (a wrong option, a link that failed) where an earlier run left its files in
    the tag's folder: the report says so with link.py's last lines, not the earlier run's outcome. And
    an error of the harness's own stops link.py and what it started."""
    work = os.path.join(scratch(), "norun")
    os.makedirs(work)
    fake = os.path.join(work, "link.py")
    with open(fake, "w") as f:
        f.write("print('a link that failed: words of its own')\n")
    tag = os.path.join(work, "port-out", "t")
    os.makedirs(os.path.join(tag, "run"))
    with open(os.path.join(tag, "run.txt"), "w") as f:
        f.write("an earlier run's own words\n")
    os.utime(os.path.join(tag, "run.txt"), (1.0, 1.0))
    words = ["--name", "n", "--tag", "t", "--seconds", "5", "--no-data", "--link", fake, "--out",
             os.path.join(work, "play"), "--port-out", os.path.join(work, "port-out")]
    code, text = capture(words)
    with open(os.path.join(work, "play", "n", "report.txt")) as f:
        report = f.read()
    assert code == 1 and "made no run" in report and "words of its own" in report and "earlier run" not in report, report
    assert "made no run" in text and not os.path.exists(os.path.join(work, "play", "n", "root")), text
    # (the name and the tag are free again: the same words run again)
    assert capture(words)[0] == 1
    # the run folder's time where there is none, and a folder that goes between two looks
    assert run.folder_time(os.path.join(work, "nothing")) is None and run.folder_time(tag) > 1.0
    with open(fake, "w") as f:
        f.write("import os, time\nopen(os.path.join(os.path.dirname(__file__), 'pid'), 'w').write(str(os.getpid()))\n"
                "time.sleep(60)\n")
    kept, calls = run.folder_time, []

    def failing(path):
        calls.append(path)
        if os.path.exists(os.path.join(work, "pid")) and open(os.path.join(work, "pid")).read():
            raise ValueError("a fault of the harness")
        return None
    run.folder_time = failing
    try:
        capture(words)
        raise AssertionError("the harness's own fault was lost")
    except ValueError:
        pass
    finally:
        run.folder_time = kept
    pid = int(open(os.path.join(work, "pid")).read())
    try:
        os.kill(pid, 0)
        raise AssertionError("link.py still goes after the harness's fault")
    except ProcessLookupError:
        pass
    assert run.folder_time(work) and capture(words[:4] + ["--dry-run"] + words[4:])[0] == 0


class MadeUpMap:
    """A map file of a few hundred bytes for ways.py: two floors in the start's frame, one 1.0 higher and 4.0 away, a
    wall over most of the first, and a machine whose tilted arm joins them. FRAME is where that start is in the world."""

    BASE, FAR = 0x80060000, 0x81000000

    def __init__(self, ways):
        self.frame = ways.Frame((10.0, 20.0, 5.0), math.radians(90.0))
        self.tags, self.near = bytearray(0x20), bytearray(16)
        entries = self.put(self.tags, self.BASE, bytes(16 * 4))
        # the arm: two nodes, the second turned a little about its own x, the shape flat in its frame
        tilt = math.atan2(1.0, 4.0) / 2.0
        shape = bytearray(0x34)
        mesh = self.mesh(self.tags, self.BASE,
                         [[(-1.0, -2.1, 0.0), (1.0, -2.1, 0.0), (1.0, 2.1, 0.0), (-1.0, 2.1, 0.0)]])
        looks = self.put(self.tags, self.BASE, struct.pack("<IiI", 0, 1, self.put(
            self.tags, self.BASE, struct.pack("<hh", 1, 0) + mesh)))
        struct.pack_into("<iI", shape, 0x1c, 1, self.put(self.tags, self.BASE, struct.pack("<IiI", 0, 1, looks)))
        coll = self.put(self.tags, self.BASE, shape)
        rows = [((-1, 1, -1, 0), (0.0, 0.0, 0.5), (0.0, 0.0, 0.0, 1.0)),
                ((0, -1, -1, 0), (0.0, 0.0, 0.0), (-math.sin(tilt), 0.0, 0.0, math.cos(tilt)))]
        nodes = self.put(self.tags, self.BASE, b"".join(
            struct.pack("<I4h3f4f", 0, *(a + b + c)).ljust(0x5c, b"\0") for a, b, c in rows))
        model = bytearray(0x100)
        struct.pack_into("<2I", model, 8, 0x636f6c6c, 3)
        struct.pack_into("<iI", model, 0x78, 2, nodes)
        hlmt = self.put(self.tags, self.BASE, model)
        kind = bytearray(0xc0)
        struct.pack_into("<f", kind, 4, 2.5)
        struct.pack_into("<2I", kind, 52, 0x686c6d74, 2)
        mach = self.put(self.tags, self.BASE, kind)
        # the level: a machine turned a quarter in the start's frame, one type, three volumes, one structure
        level = bytearray(0x400)
        place = self.frame.world((6.0, 0.0, 0.0))
        machine = struct.pack("<hhI3ff", 0, 7, 0,
                              *(place + (math.radians(180.0),))).ljust(0x3c, b"\0") + struct.pack("<3I", 1, 0, 0)
        # (the third volume hangs on the machine)
        boxes = b"".join(struct.pack("<4xhh4x3f3f3f3f", 7 if k == 2 else -1, 0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, *(self.frame.world((k, 0.0, 0.0)) + (
            1.0, 1.0, 1.0))).ljust(0x44, b"\0") for k in range(3))
        far = self.structure()
        size = len(self.near)
        for at, n, data in ((0xa8, 1, machine), (0xb0, 1, struct.pack("<2I", 0x6d616368, 1).ljust(0x28, b"\0")),
                            (0x90, 2, b"".join(struct.pack("<2hI3f", k, n, 0, *self.frame.world(q)).ljust(0x54, b"\0")
                                               for k, n, q in ((1, -1, (3.0, -1.0, 0.2)), (0, 9, (30.0, 0.0, 0.0))))),
                            (0x108, 3, boxes),
                            (0x210, 1, struct.pack("<3I", 0x40000, size, self.FAR).ljust(0x44, b"\0"))):
            struct.pack_into("<iI", level, at, n, self.put(self.tags, self.BASE, data))
        level[0x300:0x30c] = b"a map's name"
        scenario = self.put(self.tags, self.BASE, level)
        for i, (group, address) in enumerate(((0x73636e72, scenario), (0x6d616368, mach), (0x686c6d74, hlmt),
                                              (0x636f6c6c, coll))):
            struct.pack_into("<4I", self.tags, entries - self.BASE + 16 * i, group, i, address, 0)
        struct.pack_into("<IiIi", self.tags, 0, self.BASE + 0x20, 0, entries, 0)
        struct.pack_into("<2I", self.near, 0, 0, far)
        head = bytearray(0x200)
        struct.pack_into("<4I", head, 0x10, 0x200, len(self.tags), 0, len(self.tags))
        self.data = bytes(head + self.tags).ljust(0x40000, b"\0") + bytes(self.near)

    @staticmethod
    def put(where, base, data):
        where.extend(b"\0" * (-len(where) % 16))
        at = base + len(where)
        where.extend(data)
        return at

    def mesh(self, where, base, faces):
        """The 0x40 bytes that head a mesh of these faces, each with edges and corners of its own."""
        planes, rows, edges, points = b"", b"", b"", b""
        for i, face in enumerate(faces):
            a, b, c = face[:3]
            u, v = [b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]
            n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
            size = math.sqrt(sum(x * x for x in n))
            n = [x / size for x in n]
            planes += struct.pack("<4f", *(n + [sum(x * y for x, y in zip(n, a))]))
            rows += struct.pack("<hHBBh", i, 4 * i, 0, 0, 0)
            edges += b"".join(struct.pack("<4H2h", 4 * i + k, 4 * i + (k + 1) % 4, 4 * i + (k + 1) % 4, 0, i, -1)
                              for k in range(4))
            points += b"".join(struct.pack("<4f", *(tuple(p) + (0.0,))) for p in face)
        head = bytearray(0x40)
        for at, data, one in ((0x08, planes, 16), (0x28, rows, 8), (0x30, edges, 12), (0x38, points, 16)):
            struct.pack_into("<iI", head, at, len(data) // one, self.put(where, base, data))
        return bytes(head)

    def structure(self):
        w = self.frame.world
        faces = [[w(q) for q in face] for face in (
            [(0.0, -2.0, 0.0), (4.0, -2.0, 0.0), (4.0, 2.0, 0.0), (0.0, 2.0, 0.0)],
            [(8.0, -2.0, 1.0), (12.0, -2.0, 1.0), (12.0, 2.0, 1.0), (8.0, 2.0, 1.0)],
            [(2.0, -2.0, 0.0), (2.0, 1.0, 0.0), (2.0, 1.0, 2.0), (2.0, -2.0, 2.0)])]
        bsp = bytearray(0x200)
        struct.pack_into("<I", bsp, 0x18, self.put(self.near, self.FAR, self.mesh(self.near, self.FAR, faces)))
        return self.put(self.near, self.FAR, bsp)


@check
def ways_over_made_up_map():
    """ways.py on a made-up map file: no way over a gap in the structure, a way over a machine's own arm
    once its shape is added, round a wall and up the tilted arm; the lists of machines and volumes; no name out of the
    file; the file only read."""
    if not os.path.exists(os.path.join(ROOT, "port", "online", "menu_fight.py")):
        raise Skip("port/online's mesh reader is not in this tree")
    import contextlib
    import io
    import ways
    folder = os.path.join(scratch(), "ways-data")
    os.makedirs(os.path.join(folder, "maps"))
    path = os.path.join(folder, "maps", "made-up")
    data = MadeUpMap(ways).data
    with open(path, "wb") as f:
        f.write(data)
    with open(os.path.join(folder, "maps", "a-short-one"), "wb") as f:
        f.write(b"no map")

    def told(*words):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = ways.main(["--data", folder, "--volumes", "3", "--frame=10,20,5,90", "--region=-1,14,-4,4,-2,4"] +
                             list(words))
        return code, out.getvalue()
    code, text = told("--", "0.5,-1.5,0", "11.5,0,1")
    assert code == 1 and "no way" in text and "the machines' 0 kept" in text, text
    code, text = told("--machines", "0", "--", "0.5,-1.5,0", "11.5,0,1")
    assert code == 0 and "the machines' 1 kept" in text, text
    way = [tuple(float(x) for x in q.split(",")) for q in re.findall(r"\(([^()]*)\)", text.split(": ")[-1])]
    assert dist3(way[0], (0.5, -1.5, 0.0)) < 0.3 and dist3(way[-1], (11.5, 0.0, 1.0)) < 0.3, way
    # round the wall's end, and up the arm between the floors (its height at its middle is 0.5)
    assert max(q[1] for q in way if q[0] < 4.0) > 1.0, way
    over = [a[2] + (6.0 - a[0]) / (b[0] - a[0]) * (b[2] - a[2]) for a, b in zip(way, way[1:]) if a[0] <= 6.0 < b[0]]
    assert len(over) == 1 and 0.2 < over[0] < 0.8, (over, way)
    code, text = told("--boxes", "2")
    assert "in the frame of script object 7" in text and "volume 2: (%.2f, %.2f, %.2f)" % ways.Frame(
        (10.0, 20.0, 5.0), math.radians(90.0)).world((2.0, 0.0, 0.0)) in text, text
    code, text = told("--list", "--boxes", "1")
    assert "hangs" not in text, text
    assert code == 0 and "machine 0: type 0, script object 7, at (6.00, 0.00, 0.00), 5.0 across, not by itself" in text, text
    assert "volume 1: (1.00, 0.00, 0.00)" in text and "1.00 high" in text, text
    # the weapons the level keeps, those in the region only
    code, text = told("--weapons")
    assert code == 0 and text == "weapon 0: type 1, script object -1, at (3.00, -1.00, 0.20)\n", text
    assert "name" not in text
    with open(path, "rb") as f:
        assert f.read() == data
    # a surface far wider than the region is cut to it
    part = ways.Part.__new__(ways.Part)
    part.frame, part.region = ways.Frame((0.0, 0.0, 0.0), 0.0), (-1.0, 1.0, -1.0, 1.0, -1.0, 1.0)
    cut = part.cropped([[-900.0, -900.0, 0.0], [900.0, -900.0, 0.0], [900.0, 900.0, 0.0], [-900.0, 900.0, 0.0]])
    assert sorted(tuple(round(x, 6) for x in c) for c in cut) == [
        (-1.0, -1.0, 0.0), (-1.0, 1.0, 0.0), (1.0, -1.0, 0.0), (1.0, 1.0, 0.0)], cut


@check
def later_levels_lists():
    """later.py's lists for the eighth to the fifteenth level: every goal a volume the level has or a wait that is told, no goal of
    two levels, each wait of a kind the driver knows, and the changes between structures."""
    import later
    drive = load_drive()
    kinds = {"wait": 0, "hold": 0, "use": 1, "stand": 1, "fall": 1, "leap": 1, "board": 1, "aboard": 1}
    needs = {"global": 1, "clear": 1, "device": (2, 3), "structure": 1, "runs": 1, "ended": 1, "ticks": 1, "inside": 1, "near": 2, "presses": 1,
             "below": (1, 3), "above": 1, "lost": 1, "again": 1}
    assert sorted(lv["thousand"] for lv in later.LEVELS.values()) == list(range(5000, 13000, 1000))
    assert len(set(later.ALL_GOALS)) == len(later.ALL_GOALS)
    assert not set(later.ALL_GOALS) & set(drive.GOALS + drive.GOALS4 + drive.GOALS5 + drive.GOALS6 + drive.GOALS7)
    for count, lv in later.LEVELS.items():
        for g in lv["goals"]:
            assert later.level_of(g) == count, g
            if isinstance(g, int):
                assert 0 <= g - lv["thousand"] < count, g
            else:
                assert (g in lv["waits"]) != g.startswith("over"), g
        assert lv["goals"][-1].startswith("over") and set(lv["waits"]) <= set(lv["goals"]), count
        for name, steps in lv["waits"].items():
            for what, *rest in steps:
                place = rest.pop(0) if kinds[what] else None
                assert place is None or len(place) in (3, 4) or all(isinstance(n, int) for n in place) or \
                    what == "aboard" and len(place) == 2 and isinstance(place[0], int), (name, place)
                if what in ("use", "leap") and isinstance(rest[0][0], float):
                    assert len(rest.pop(0)) == {"use": 2, "leap": 3}[what], name        # (the side it is used from, or where a jump begins)
                assert rest, name
                for c in rest:
                    assert len(c) - 1 in (needs[c[0]] if isinstance(needs[c[0]], tuple) else (needs[c[0]],)), (name, c)
        reached = {a for _, a, _ in lv["switches"]} | {b for _, _, b in lv["switches"]}
        assert all(0 <= v < count and a != b for v, a, b in lv["switches"]) and len(reached) > 1, count
        assert all(isinstance(g, int) and g in lv["goals"] for g in lv.get("at once", ())), count
    # at the edge of a hole the first of two waits for the second, for so long at the most; one alone goes in at once
    for way, own, most in (("shared", (6.0, 0.0, 0.0), 300), ("shared", (1.0, 0.0, 0.0), 0), ("shared", (1.0, 0.0, -4.0), 0), ("shared", None, 0), ("new", (6.0, 0.0, 0.0), 0)):
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=" + way]))
        d.beside_me().own = own
        waited = next(t for t in range(0, 900, 4) if not d.for_other(1000 + t, (0.0, 0.0, 0.0), ("down10a", 2)))
        assert waited == most, (way, own, waited)
    # whoever stands near is a rock to the planner, but not in every third plan for a goal that has held the unit
    asked = []
    for held in range(6):
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
        d.later_begin(1.0, 100, 112, (0.0, 0.0, 0.0), 6031)
        d.s.update(planner=type("P", (), {"volumes": 112, "ask": lambda self, **q: asked.append(q["held"]) or 1, "got": lambda self, n: None, "close": lambda self: None})(),
                   actors=[(1, 0, 2, (2.0, 0.0, 0.0))], later_blocks={6031: held})
        d.later_go(5.0, 200, {}, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), 6031, {"point": (5.0, 0.0, 0.0), "near": 0.5})
    assert [len(h) for h in asked] == [1, 1, 0, 1, 1, 0], asked
    # a volume whose scene takes the unit away counts as soon as it is in there, any other after so many ticks
    for goal, ticks in ((8017, 0), (8015, 0), (8014, later.INSIDE)):
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
        d.later_begin(1.0, 100, 79, (0.0, 0.0, 0.0), goal)
        d.box_of = lambda reads, n: ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (-1.0, -1.0, -1.0), (2.0, 2.0, 2.0))
        gone = 0
        while d.goals[d.s["goal"]] == goal and gone <= 60:
            d.later_walk(5.0, 200 + gone, {}, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), goal)
            gone += 1
        assert gone == ticks + 1, (goal, gone)
    # on the great car the unit steps back toward its middle line when it has been pushed off that, no oftener than every 14 ticks
    d, steps = drive.Driver(lambda lines: None, lambda: "", lambda text: None), []
    d.later_begin(1.0, 100, 79, (0.0, 0.0, 0.0), "car11")
    d.push = lambda pos, fw, to, ticks, *_, **k: steps.append((pos, to, ticks))
    for k in range(12):
        d.later_walk(5.0, 200 + 4 * k, {}, (3.0 * k, -39.5, 312.0), (1.0, 0.0, 0.0), "car11")
    assert not steps, steps
    for k in range(12):
        d.later_walk(5.0, 300 + 4 * k, {}, (3.0 * k, -41.0, 312.0), (1.0, 0.0, 0.0), "car11")
    assert len(steps) == 3 and all(to[0] == pos[0] and to[1] == -39.3 and 3 <= n <= 12 for pos, to, n in steps), steps
    assert all(isinstance(lv.get("middle", {}), dict) and set(lv.get("middle", {})) <= set(lv["waits"]) for lv in later.LEVELS.values())
    # in a scene nothing is pressed toward a volume; it is what a level's last volume waits for, though the unit is not seen in there
    assert drive.SCENE in drive.WATCHES
    for goal, over in ((8015, True), (8014, False)):
        sent, logs = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.later_begin(1.0, 100, 79, (0.0, 0.0, 0.0), goal)
        d.later_go = lambda *a: sent.append("a walk")
        d.box_of = lambda reads, n: ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (50.0, 0.0, 0.0), (2.0, 2.0, 2.0))
        d.s["later_way"] = {}
        del sent[:]
        for k, scene in enumerate((0x10000, 0x10100, 0x100, 0x100)):
            d.later_walk(5.0, 200 + k, {drive.SCENE: scene}, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), d.goals[d.s["goal"]])
        assert sent.count("a walk") == 1 and not any("a-button" in str(l) for l in sent), sent
        assert (d.goals[d.s["goal"]] == "over11") == over and any("its scene plays" in l for l in logs) == over, (goal, logs)
    assert later.level_of("none") is None
    assert drive.parse_opts(["resume=7002"])["resume"] == 7002 and drive.parse_opts(["resume=lift9"])["resume"] == "lift9"


@check
def later_ways_over_made_up_map():
    """later.py's planner on the made-up map file, by its own process: a way to a volume and to a place, round a place that held the
    unit, "near" where the floors end, "no floor" in the air, the machine's arm laid in where a level names it, the grid kept and
    used again; and on floors made by hand, no way along an edge or up a rock face where there is another, and none through a
    door that nothing opens."""
    if not os.path.exists(os.path.join(ROOT, "port", "online", "menu_fight.py")):
        raise Skip("port/online's mesh reader is not in this tree")
    import later
    import ways
    folder, kept = os.path.join(scratch(), "later-data"), os.path.join(scratch(), "later-grids")
    os.makedirs(os.path.join(folder, "maps"))
    with open(os.path.join(folder, "maps", "made-up"), "wb") as f:
        f.write(MadeUpMap(ways).data)
    world = ways.Frame((10.0, 20.0, 5.0), math.radians(90.0)).world

    def answers(*questions):
        planner = later.Planner(folder, 3, kept)
        try:
            for q in questions:
                n, until = planner.ask(**dict(q, structure=0)), time.time() + 60.0
                got = planner.got(n)
                while got is None and time.time() < until:
                    time.sleep(0.02)
                    got = planner.got(n)
                yield got
        finally:
            planner.close()
            assert planner.process.wait(20) == 0
    start = world((0.5, -1.5, 0.0))
    got = list(answers({"at": start, "volume": 1}, {"at": start, "point": world((3.5, -1.5, 0.0))},
                       {"at": start, "point": world((11.5, 0.0, 1.0))}, {"at": world((0.5, 0.0, 9.0)), "volume": 1},
                       {"at": start, "machines": 1}, {"machines": world((6.0, 0.0, 0.0))}))
    assert [g["end"] for g in got[:4]] == ["there", "there", "near", "no floor"], got
    assert got[0]["to"] == 1 and got[3]["way"] == [] and got[4]["end"] == "failed", got
    assert [m[1:3] for m in got[5]["machines"]] == [[0, 7]], got[5]
    mid = [q for q in got[1]["way"]]
    assert max(math.dist(q[:2], world((2.0, -0.5, 0.0))[:2]) for q in mid) > 1.5, mid         # (round the wall's end)
    path = os.path.join(kept, "3.0.pickle")
    before = os.stat(path).st_mtime_ns
    held = world((1.5, 1.5, 0.0))
    one, = answers({"at": start, "point": world((3.5, -1.5, 0.0)), "held": [held]})
    assert one["end"] == "there" and os.stat(path).st_mtime_ns == before, one
    # laid out ahead: by a process of its own, once, and what it leaves is what the planner lays out itself; a planner that wants the
    # floors while another process is at them waits for that one's file
    early, planner, free = os.path.join(scratch(), "later-early"), None, later.memory_free
    try:
        planner = later.Planner(folder, 3, early)
        assert later.memory_free() > 0.0
        later.memory_free = lambda: later.AHEAD_FREE - 1.0
        planner.ahead([0])
        assert planner.laying is None and not planner.before, "laid out ahead with little memory free"
        later.memory_free = lambda: later.AHEAD_FREE + 1.0
        planner.ahead([0])
        first = planner.laying
        planner.ahead([0])
        assert first is not None and first.wait(60) == 0 and planner.laying is first
        planner.ahead([0])
        assert planner.laying is first, "laid out twice"
        with open(path, "rb") as a, open(os.path.join(early, "3.0.pickle"), "rb") as b:
            assert a.read() == b.read()
        planner.ahead([1])          # (a structure the level does not have: its process fails, and nothing waits for it)
        assert planner.laying is not first and planner.laying.wait(60) != 0
        nowhere = later.Planner.__new__(later.Planner)
        nowhere.kept, nowhere.before, nowhere.laying = None, set(), None
        nowhere.ahead([0])
        assert nowhere.laying is None, "with no folder to keep them in there is nothing to lay out ahead"
    finally:
        later.memory_free = free
        if planner:
            planner.close()
            planner.process.wait(20)
    # one whose run is gone ends by itself, and takes its unfinished file with it (the lock it waits for is this check's)
    part = os.path.join(early, "3.8.pickle")
    with open(part + ".lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        run_ = subprocess.Popen([sys.executable, "-c", "import subprocess, sys\np = subprocess.Popen(sys.argv[1:])\nprint(p.pid, flush=True)\nsys.stdin.read()",
                                 sys.executable, later.__file__, "--lay", "8", "--data", folder, "--volumes", "3", "--grids", early],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        layer = int(run_.stdout.readline())
        time.sleep(1.0)
        with open("%s.%d" % (part, layer), "w") as f:
            f.write("unfinished")
        assert os.path.exists("/proc/%d" % layer)
        run_.stdin.close()
        run_.wait(20)
        until = time.time() + 20.0
        while os.path.exists("%s.%d" % (part, layer)) and time.time() < until:
            time.sleep(0.1)
        assert not os.path.exists("%s.%d" % (part, layer)), "a process that lays floors out outlives its run"
    floors, laid, went = later.Floors(folder, 3, early), [], []
    floors.lay = lambda st: laid.append(st) or {"floors": {}, "solid": {}, "low": 0.0}
    other = os.path.join(early, "3.7.pickle")
    with open(other + ".lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        waits = threading.Thread(target=lambda: (floors.keep(7, other), went.append(1)))
        waits.start()
        time.sleep(0.3)
        assert not went and not laid
        with open(other, "wb") as f:
            f.write(b"the other one's")
    waits.join(20)
    assert went and not laid, "laid out again beside the process that had just done it"
    later.LEVELS[3] = {"machines": {0: (7,)}}
    try:
        floors = later.Floors(folder, 3)
        assert floors.answer({"at": start, "point": world((11.5, 0.0, 1.0)), "structure": 0})["end"] == "there"
    finally:
        del later.LEVELS[3]

    # by hand: a floor 21 wide with a ledge 3 wide beside a fall as the straight way, and a rock face 1.4 a step
    f = later.Floors.__new__(later.Floors)
    f.w, f.f, f.doors = ways, ways.menu_fight, []
    was = f.f.STEP, f.f.JUMP, f.f.DROP
    try:
        f.f.STEP, f.f.JUMP, f.f.DROP = ways.STEP, later.JUMP, later.DROP
        mesh = f.f.Mesh()
        mesh.floors, mesh.solid, mesh.low = {}, {}, -20.0
        for x in range(41):
            for y in range(21):
                if y < 3 or y > 8 or x < 6 or x > 34:
                    mesh.floors[(x, y)] = (0.0,)
        over = f.f.Ways(mesh)
        found, whole, _ = f.way(over, (2, 1, 0), None, over.point((38, 1, 0)), 0.5, [])
        assert whole and max(p[1] for p, _ in found) > 9, found
        line = f.smooth(over, found)
        assert len(line) < len(found) / 3 and max(q[1] for q in line) > 9 * 0.2, line
        mesh.floors = dict(((x, y), (0.28 * max(0, min(x - 10, 10)) if y < 6 else 0.1 * max(0, min(x - 10, 28)),))
                           for x in range(41) for y in range(21))
        over = f.f.Ways(mesh)
        found, whole, _ = f.way(over, (2, 1, 0), None, over.point((38, 12, 0)), 0.5, [])
        assert whole and all(p[1] >= 6 for p, _ in found if 13 <= p[0] <= 20), found
        # (a door that nothing opens, across the straight way: round its end, and no straight line through it)
        mesh.floors = dict(((x, y), (0.0,)) for x in range(41) for y in range(21))
        over, corner = f.f.Ways(mesh), f.f.Ways(mesh).point((20, 0, 0))
        f.doors = [((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (corner[0], corner[1], -0.2), (0.3, 2.4, 2.0))]
        a, b = (2, 1, 0), (38, 1, 0)
        found, whole, _ = f.way(over, a, None, over.point(b), 0.5, f.doors)
        line = f.smooth(over, found)
        assert whole and all(p[1] > 13 for p, _ in found if p[0] in (20, 21)) and len(line) > 2, (found, line)
        for p, q in zip(line, line[1:]):
            for k in range(41):
                at = [p[m] + (q[m] - p[m]) * k / 40.0 for m in range(3)]
                assert not f.within(at, f.doors, 0.05), (p, q)
        f.doors = []
        assert max(p[1] for p, _ in f.way(over, a, None, over.point(b), 0.5, [])[0]) < 6
    finally:
        f.f.STEP, f.f.JUMP, f.f.DROP = was


@check
def later_planner_box():
    """The box the later levels' planner lays a structure's floors out in: round the volumes inside the structure, not round
    those of another one far off; never larger than round all of them, nor where fewer than three are inside; and the volumes that a level
    names for a structure count before that. ways.py hands the structure's own extent to a region that asks for it."""
    drive = load_drive()
    import later
    import ways
    axes = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))
    at = [(10.0 * i, 0.0, 0.0) for i in range(6)] + [(900.0 + 10.0 * i, 40.0, 700.0) for i in range(6)]
    f = later.Floors.__new__(later.Floors)
    f.volumes, f.w = -1, argparse.Namespace(drive=drive)
    f.memory = argparse.Namespace(carrier=lambda i: 4 if i == 12 else -1)
    f.boxes = dict((i, axes + (p, (2.0, 2.0, 2.0))) for i, p in enumerate(at + [(20.0, 0.0, 400.0)]))
    side, under, over = later.MARGIN, later.UNDER, later.OVER
    whole, low = f.region(1), f.region(1, (-20.0, 80.0, -9.0, 9.0, -5.0, 9.0))
    assert whole == (-side, 952.0 + side, -side, 42.0 + side, -under, 702.0 + over), whole
    assert low == (-side, 52.0 + side, -side, 2.0 + side, -under, 2.0 + over), low
    assert f.region(1, (-20.0, 15.0, -9.0, 9.0, -5.0, 9.0)) == whole and f.region(1, (-20.0, 2000.0, -9.0, 99.0, -5.0, 999.0)) == whole
    later.LEVELS[-1] = {"near": {1: (6, 7)}}
    try:
        assert f.region(1, (-20.0, 80.0, -9.0, 9.0, -5.0, 9.0)) == (900.0 - side, 912.0 + side, 40.0 - side, 42.0 + side, 700.0 - under, 702.0 + over)
    finally:
        del later.LEVELS[-1]
    # (one surface as it is, one twice as large and moved)
    square = ([[0.0, 0.0, 0.0], [4.0, 0.0, 0.0], [4.0, 4.0, 1.0], [0.0, 4.0, 1.0]], [0.0, 0.0, 1.0])
    seen = []

    class Seen(Exception):
        pass

    def region(extent):
        seen.append(extent)
        raise Seen()
    part = ways.Part.__new__(ways.Part)
    part.frame, part.region, part.more = ways.Frame((0.0, 0.0, 0.0), 0.0), region, []
    try:
        part.share([([square], None), ([square], (2.0,) + axes[0] + axes[1] + axes[2] + (100.0, -50.0, 7.0))])
    except Seen:
        pass
    assert [round(v, 6) for v in seen[0]] == [0.0, 108.0, -50.0, 4.0, 0.0, 9.0], seen


@check
def later_walk_on_made_up_floors():
    """later.py's walk with no game and a planner that knows straight lines only: into a volume and counted after 45 ticks, before a
    control on the side the step names with the button held there, straight over a gap the floors do not have, held at a corner and
    past it by a step aside, a wait that ends by a global, and the last goal, where nothing is pressed."""
    import later
    drive = load_drive()
    box = lambda x, y: ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (x, y, -0.5), (2.0, 2.0, 3.0))
    boxes = {0: box(5.0, 0.0), 1: box(20.0, 0.0)}
    level = {"name": "made up", "thousand": 90000, "friends": (), "switches": ((0, 0, 1),),
             "goals": (90000, "control", "gap", "wait", "over"),
             "waits": {"control": (("use", (10.0, 1.0, 0.6), (0.0, -0.8), ("global", 7)),),
                       "gap": (("fall", (21.0, 1.0, 0.0, 30.0), ("inside", 1)),),
                       "wait": (("wait", ("global", 8)),)}}

    class Lines:
        volumes, asked, early = 4, 0, []

        def ahead(self, structures):
            self.early.append(structures)

        def ask(self, **q):
            self.asked += 1
            self.last = q
            return self.asked

        def got(self, number):
            if "machines" in self.last:
                return {"machines": []}
            to = self.last.get("point") or [boxes[self.last["volume"]][3][k] + 1.0 for k in (0, 1)]
            return {"way": [list(self.last["at"]) + ["walk"], [to[0], to[1], 0.0, "walk"]], "end": "there", "to": self.last.get("volume")}

        def close(self):
            pass
    later.LEVELS[4] = level
    try:
        sent, logs = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.later_begin(1.0, 1000, 4, (0.0, 1.0, 0.0))
        d.s["planner"] = Lines()
        d.box_of = lambda reads, n: boxes.get(n)
        d.holds = lambda c, tick, reads, pos, since: "global %d" % c[1] if c[0] == "global" and c[1] in on else \
            None if c[0] == "global" else later.Later.holds(d, c, tick, reads, pos, since)
        turned = []
        d.look_to = lambda place, pos, fw, tick, most=5.0: turned.append(place) or False
        pos, fw, stick, due, on, pressed, seen = [0.0, 1.0, 0.0], (1.0, 0.0, 0.0), (0.0, 0.0), [], set(), [], set()
        for tick in range(1000, 9000):
            if tick % 4 == 0:
                goal = d.goals[d.s["goal"]]
                seen.add(goal)
                sent.clear()
                d.later_walk(tick / 30.0, tick, {}, tuple(pos), fw, goal)
                for lines in sent:
                    at = tick
                    for l in lines if isinstance(lines, (list, tuple)) else lines.split("\n"):
                        w = l.split()
                        at += int(w[0].strip("+t"))
                        due = [] if w[1] == "drop" else due + [(at, w[1:])]
                if goal == "wait" and tick - d.s["passed"][-1][1] > 200:
                    on.add(8)
            for at, w in [x for x in due if x[0] <= tick]:
                if w[:2] == ["stick", "left"]:
                    stick = (float(w[2]), float(w[3]))
                elif w[:2] == ["press", "x-button"]:
                    pressed.append((tuple(pos), goal))
                    on.add(7)
            due = [x for x in due if x[0] > tick]
            x, y = pos[0] + 0.066 * stick[1], pos[1] - 0.066 * stick[0]
            if not (15.0 < x < 15.5 and pos[1] < 1.6):      # (a corner in the straight line; the unit slides along it)
                pos[0] = x
            if not (15.0 < pos[0] < 15.5 and y < 1.6):
                pos[1] = y
            if goal == "over":
                assert not due and stick == (0.0, 0.0), (due, stick)
                break
        assert Lines.early and all(e == [1] for e in Lines.early), Lines.early        # (the one structure a switch leads to from here)
        assert [g for g, _ in d.s["passed"]] == [90000, "control", "gap", "wait"], (pos, logs[-6:])
        (where, name), = set(pressed)
        assert name == "control" and math.dist(where[:2], (10.0, 0.2)) <= 0.36 and turned[-1] == (10.0, 1.0, 0.6), pressed
        assert d.s["passed"][3][1] - d.s["passed"][2][1] >= 200 and seen == set(level["goals"]), d.s["passed"]
    finally:
        del later.LEVELS[4]


@check
def later_jumps_and_columns():
    """later.py's lesser means of getting on: a column that carries upwards joins two floors for the planner and is stood in until it has
    carried the unit; a jump from one place to another, made again when it falls short and begun over when the unit stands too low; a
    walk that waits for a wide turn of the view and goes back onto its line first; no step of a fight toward a fall; and the lists of
    columns and of edges."""
    import later
    import ways
    drive = load_drive()
    for count, lv in later.LEVELS.items():
        assert set(lv.get("edges", ())) <= set(lv["goals"]), count
        for st, columns in lv.get("carried", {}).items():
            assert isinstance(st, int) and all(len(a) == len(b) == 3 and b[2] > a[2] + 1.0 and math.dist(a[:2], b[:2]) < 2.0
                                               for a, b in columns), (count, columns)
    # by hand: a floor, another 3.0 above its far end, and a column up to that one
    if os.path.exists(os.path.join(ROOT, "port", "online", "menu_fight.py")):
        f = later.Floors.__new__(later.Floors)
        f.w, f.f, f.doors, f.boxes, f.volumes = ways, ways.menu_fight, [], {}, 5
        was = f.f.STEP, f.f.JUMP, f.f.DROP
        try:
            f.f.STEP, f.f.JUMP, f.f.DROP = ways.STEP, later.JUMP, later.DROP
            mesh = f.f.Mesh()
            mesh.solid, mesh.low = {}, -20.0
            mesh.floors = dict(((x, y), (0.0,)) for x in range(20) for y in range(12))
            mesh.floors.update(((x, y), (3.0,)) for x in range(22, 40) for y in range(12))
            over = f.f.Ways(mesh)
            f.grid = lambda st: over
            at, to, low, high = (over.point(p) for p in ((2, 2, 0), (36, 9, 0), (17, 6, 0), (24, 6, 0)))
            q = {"at": at, "point": to, "structure": 0}
            later.LEVELS[5] = {}
            assert f.answer(q)["end"] == "near", f.answer(q)
            later.LEVELS[5] = {"carried": {0: ((low, high),)}}
            got = f.answer(q)
            up = [i for i, p in enumerate(got["way"]) if p[3] == "carried"]
            assert got["end"] == "there" and len(up) == 1 and math.dist(got["way"][up[0]][:3], high) < 0.3, got
            assert math.dist(got["way"][up[0] - 1][:3], low) < 0.5, got
            assert f.answer(dict(q, structure=1))["end"] == "near"
            # (a volume with no floor of this structure near it is asked for after the switches; where those lead nowhere, and where
            # a floor is near it, as ever)
            box = lambda x, y, z: ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (x, y, z), (0.8, 0.8, 1.0))
            asked, real = [], f.way
            f.way = lambda ways_, start, b, *more: asked.append(b[3][0] if b else None) or real(ways_, start, b, *more)
            f.boxes = {1: box(300.0, 0.0, 0.0), 2: box(3.0, 1.0, -0.2), 3: box(200.0, 0.0, 0.0), 4: box(3.0, 1.0, 1.5)}
            for goal, switches, end, order in ((1, (2,), ("switch", 2), [3.0]), (1, (3, 2), ("switch", 2), [200.0, 3.0]), (1, (3,), ("near", 1), [200.0, 300.0]),
                                               (2, (3,), ("there", 2), [3.0]), (4, (2,), ("near", 4), [3.0])):
                del asked[:]
                got = f.answer({"at": at, "volume": goal, "switches": switches, "structure": 0})
                assert (got["end"], got["to"]) == end and asked == order, (goal, switches, got["end"], got.get("to"), asked)
            f.boxes = {}
            del f.way
            # (the floor round the unit: no step toward the fall at its end or along its brink, any other, and up to a wall)
            mesh.solid = dict(((5, y), mesh.layers(0.0, 2.0)) for y in range(12))
            for y in range(12):
                del mesh.floors[(5, y)]
            d = drive.Driver(lambda *a: None, lambda: "", lambda *a: None)
            here = over.point((16, 6, 0))
            d.s.update(ground=f.answer({"ground": here, "structure": 0})["ground"], trail=[(here[0] + 0.4, here[1], 0.0)])
            assert [d.later_footing(here, math.radians(a), 0.6) for a in (0, 180)] == [False, True], d.s["ground"]
            assert d.later_footing(over.point((9, 6, 0)), math.pi, 1.5) and not d.later_footing(over.point((9, 6, 0)), 0.0, 2.2)
            assert not d.later_footing(over.point((18, 6, 0)), math.pi / 2, 0.6)
            # (a gap of 0.4 is a curb's and no fall, one of 0.6 is)
            for gone, ok in ((12,), True), ((12, 13), True), ((12, 13, 14), False):
                kept = dict(mesh.floors)
                for c in [c for c in mesh.floors if c[0] in gone]:
                    del mesh.floors[c]
                d.s["ground"] = f.answer({"ground": over.point((9, 6, 0)), "structure": 0})["ground"]
                assert d.later_footing(over.point((9, 6, 0)), 0.0, 0.6) == ok, (gone, d.s["ground"])
                mesh.floors.clear()
                mesh.floors.update(kept)
            d.s["ground"] = f.answer({"ground": here, "structure": 0})["ground"]
            # (not known, at another height: before a goal of "edges" only toward where it has stood)
            up = here[:2] + (1.5,)
            d.s["trail"].append((up[0] + 0.4, up[1], 1.5))
            d.s.update(later=5, goal=0)
            later.LEVELS[5] = {"goals": ("up",)}
            assert all(d.later_footing(up, math.radians(a), 0.6) for a in (0, 180))
            later.LEVELS[5] = {"goals": ("up",), "edges": ("up",)}
            assert [d.later_footing(up, math.radians(a), 0.6) for a in (0, 180)] == [True, False]
        finally:
            later.LEVELS.pop(5, None)
            f.f.STEP, f.f.JUMP, f.f.DROP = was
    # the walk over such a way: in the column nothing is pressed until the unit is up
    sent, logs = [], []
    d = drive.Driver(sent.append, lambda: "", logs.append)
    d.look_to = lambda *a, **k: False
    d.s.update(later=5, view=(0.0, 0.0))
    w = {"way": [(0.0, 0.0, 0.0, "walk"), (4.0, 0.0, 0.0, "walk"), (5.0, 0.0, 3.0, "carried"), (9.0, 0.0, 3.0, "walk")], "i": 2, "best": None,
         "tried": 0, "end": "there", "t": 100, "key": 1, "st": 0, "aim": None}
    stick = lambda: [tuple(float(v) for v in l.split()[3:5]) for lines in sent for l in lines if l.split()[1:3] == ["stick", "left"]]
    d.later_follow(1.0, 100, {}, (4.05, 0.0, 0.0), (1.0, 0.0, 0.0), 1, w)
    d.later_follow(1.0, 104, {}, (4.05, 0.0, 1.8), (1.0, 0.0, 0.0), 1, w)
    assert not [v for v in stick() if v != (0.0, 0.0)] and w["i"] == 2, sent
    d.later_follow(1.0, 108, {}, (4.05, 0.0, 2.9), (1.0, 0.0, 0.0), 1, w)
    assert stick()[0][1] > 0.6 and abs(stick()[0][0]) < 0.05, sent
    # a wide turn is waited for, and only so long; from beside the way back onto it, in a slant
    way = lambda: dict(w, way=[(0.0, 0.0, 0.0, "walk"), (8.0, 0.0, 0.0, "walk")], i=1, best=None, tried=0)
    d.look = drive.Look(ToyAim.CURVE, ToyAim.THRESHOLD, ToyAim.RAMPS, ToyAim.SPEED)
    still, walked = 0, None
    for k in range(20):
        sent.clear()
        d.s["view"] = (120.0, 0.0)
        d.later_follow(1.0 + k, 200 + 4 * k, {}, (2.0, 0.0, 0.0), (math.cos(math.radians(120.0)), math.sin(math.radians(120.0)), 0.0), 1, way())
        if stick()[0] != (0.0, 0.0):
            walked = k
            break
        still += 1
    assert still == walked == 12, (still, walked, sent)
    sent.clear()
    d.s["view"] = (0.0, 0.0)
    d.later_follow(40.0, 600, {}, (2.0, 0.6, 0.0), (1.0, 0.0, 0.0), 1, way())
    assert abs(math.degrees(math.atan2(stick()[0][0], stick()[0][1])) - math.degrees(math.atan2(0.6, 1.2))) < 2.0, sent
    # held: a jump on, then a step to each side, but beside a shaft only over places the unit has stood on
    for edge, trail, moves in ((False, (), 3), (True, (), 0), (True, [(2.0 + 0.3 * k, 0.0, 0.0) for k in range(-9, 9)], 1)):
        later.LEVELS[5] = {"goals": ("up",), "edges": ("up",) if edge else ()}
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.look_to, pushes = lambda *a, **k: False, []
        d.s.update(later=5, goal=0, view=(0.0, 0.0), trail=trail, planner=type("P", (), {"ask": lambda self, **q: 1, "got": lambda self, n: None})())
        d.push = lambda *a, **k: pushes.append(k.get("jump")) or True
        held = way()
        for tick in range(2000, 2190, 4):
            d.later_follow(tick / 30.0, tick, {}, (2.0, 0.0, 0.0), (1.0, 0.0, 0.0), 1, held)
        assert len([1 for j in pushes if j]) == (2 if moves else 0) and len(pushes) == {3: 4, 0: 0, 1: 2}[moves], (edge, pushes)
    # (and never while the view still turns: the stick would be taken from another view)
    d.s.update(later_look=2210)
    held.update(best=(1, 6.0, 2150), tried=0, until=None, way=way()["way"], i=1)
    for tick in range(2200, 2220, 4):
        d.later_follow(tick / 30.0, tick, {}, (2.0, 0.0, 0.0), (1.0, 0.0, 0.0), 1, held)
        assert len(pushes) == (2 if tick < 2210 else 3), (tick, pushes)
    # (before a low rim: hopped onto where the way itself goes down behind it, not where the fall behind it is none of the way's)
    later.LEVELS[5] = {"goals": ("up",)}
    for behind, hops in (("drop", 2), ("walk", 0)):
        d.s.update(later_look=0, ground={"at": (2.0, 0.0, 0.0), "corner": [-1.0, -3.0], "size": 0.2, "rows": ["." * 18 + "o" * 12] * 30})
        rim = dict(way(), way=[(0.0, 0.0, 0.0, "walk"), (2.5, 0.0, 0.2, "walk"), (3.2, 0.0, -3.4 if behind == "drop" else 0.2, behind)])
        del pushes[:]
        for tick in range(2400, 2500, 4):
            d.later_follow(tick / 30.0, tick, {}, (2.0, 0.0, 0.0), (1.0, 0.0, 0.0), 1, rim)
        assert pushes == ["crouched"] * hops, (behind, pushes)
    # (where the floors go no nearer: from the second time on one hop toward the goal, but into no fall)
    for blocks, letter, hops in ((0, ".", 0), (1, ".", 1), (1, "o", 0)):
        later.LEVELS[5] = {"goals": ("up",)}
        d.s.update(later_blocks={1: blocks}, ground={"at": (2.0, 0.0, 0.0), "corner": [-1.0, -3.0], "size": 0.2, "rows": [letter * 30] * 30})
        d.look_to, near = lambda *a, **k: False, dict(way(), way=[], end="near", aim=(9.0, 0.0, 0.0), key=1)
        del pushes[:]
        for tick in range(2300, 2352, 4):
            d.later_blocked(tick / 30.0, tick, {}, (2.0, 0.0, 0.0), (1.0, 0.0, 0.0), 1, near, "the floors go no nearer")
        assert pushes == ["crouched"] * hops, (blocks, letter, pushes)
    d.s.pop("ground")
    del later.LEVELS[5]
    # the jump: to its place first, then crouched over, again after 70 ticks, and from the first step again from below
    later.LEVELS[5] = {"name": "made up", "thousand": 91000, "goals": ("up", "over"),
                       "waits": {"up": (("fall", (0.0, 0.0, 0.0, 9.0), ("near", (0.0, 0.0, 0.0), 0.4)),
                                        ("leap", (2.0, 0.0, 1.6), (0.0, 0.0, 0.0), ("above", 1.4), ("lost", -1.0)))}}
    try:
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.later_begin(1.0, 1000, 5, (0.0, 0.0, 0.0))
        jumps, seen = [], []

        def push(pos, fw, target, ticks, tick, why, jump=False, pace=1.0):
            jumps.append((tick, target, jump))
            return True
        d.push = push
        step = lambda tick, *pos: (d.later_walk(tick / 30.0, tick, {}, pos, (1.0, 0.0, 0.0), "up"), seen.append(d.s["later_step"].get("up", (None,))[0]))
        step(1000, 0.1, 0.0, 0.0)
        for tick in range(1004, 1160, 4):
            step(tick, 0.1, 0.0, 0.0)
        assert seen[-1] == 1 and len(jumps) == 3 and all(j[1:] == ((2.0, 0.0, 1.6), "crouched") for j in jumps), jumps
        assert all(70 < b[0] - a[0] <= 76 for a, b in zip(jumps, jumps[1:])), jumps
        step(1240, 1.0, 0.0, 0.0)
        assert jumps[-1][1:] == ((0.0, 0.0, 0.0), False), jumps[-1]
        step(1244, 1.5, 0.0, 1.7)
        assert d.s["passed"] == [], d.s["passed"]                   # (in the air: neither up nor lost)
        step(1248, 1.5, 0.0, -1.4)
        step(1252, 1.5, 0.0, -1.4)
        assert seen[-1] == 0 and "again" in "".join(logs[-2:]), logs[-3:]
        for tick, x, z in ((1256, 0.0, 0.0), (1260, 2.0, 1.6), (1264, 2.0, 1.6)):
            step(tick, x, 0.0, z)
        assert [g for g, _ in d.s["passed"]] == ["up"], (d.s["passed"], logs[-4:])
    finally:
        del later.LEVELS[5]


def dist3(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


@check
def driver_toy_world():
    drive = load_drive()
    work = os.path.join(scratch(), "toy")
    os.makedirs(work, exist_ok=True)
    kept = "\n".join([
        "825     stick left 0 -1     # the second level: a step back",
        "+10t    stick left 0 0",
        "+20t    stick left 1 0      # right, past the box",
        "+60t    stick left 0 0",
        run.HAND_OVER + " volume 5 (the toy's)",
        "+5t     stick left 1 0      # replaced by the driver",
        "+18t    stick left 0 0",
        run.GIVEN_BACK,
        "+30t    stick left 0 0      # held, then given back",
        run.HAND_OVER + " volume 0 (the toy's lift)",
        "+20t    stick left 0 1      # replaced by the driver's walk into volume 0",
        run.GIVEN_BACK,
        "+40t    stick left 0 0      # the second part held",
        run.HAND_OVER + " volume 3 (the toy's floor above)",
        "+30t    stick left 0 -1     # replaced by the driver's walk into volume 3",
        run.GIVEN_BACK,
        "level5 mark",
        "+300t   stick left 0 1      # the next level's own step",
        "+40t    stick left 0 0",
        ""])
    first, held, replaced = run.drive_cut(kept)
    assert replaced == 4 and len(held) == 7 and held[1].startswith(run.HAND_OVER + " volume 0") and \
        held[3].startswith(run.HAND_OVER + " volume 3") and held[4] == "level5 mark", (replaced, held)
    assert run.HAND_OVER not in first and "replaced by" not in first and first.endswith("+60t    stick left 0 0\n")
    followed = os.path.join(work, "followed.txt")
    with open(followed, "w") as f:
        f.write(first)
    log = []
    sent = []

    def send(lines):
        sent.extend(lines)
        with open(followed, "a") as f:
            f.write("".join(l + "\n" for l in lines))

    driver = drive.Driver(send, lambda: open(followed).read(), log.append, held, drive.parse_opts(["cell=1.0", "hints=0", "fire=0"]))
    world = ToyWorld(drive, followed)
    done = world.run(driver, 1500)
    text = "".join(log)
    assert world.given_back_T is not None, "the held lines were never given back:\n" + text[-3000:]
    assert world.inside5_at_give_back, "given back outside volume 5:\n" + text[-3000:]
    assert world.inside0_at_give_back, "given back outside volume 0:\n" + text[-3000:]
    assert world.inside3_at_give_back, "given back outside volume 3:\n" + text[-3000:]
    assert "inside volume 5" in text and "the held lines (1) given back" in text and "the next hand-over: volume 0" in text
    assert "the runtime made line" in text and "the next hand-over: volume 3" in text and "the lift is up" in text
    assert "the held lines (3) given back to the script: inside volume 3" in text
    assert done, "the walk did not reach the waits' end:\n" + "\n".join(text.splitlines()[-40:])
    # a unit that something holds beside the control's box goes back and round into it, a push at each place, and is
    # not pushed at the same spot until its walks are over
    held5 = drive.Driver([].extend, lambda: "", [].append, ["x"], drive.parse_opts([]))
    mid = (0.0, -5.14)
    reads5 = {drive.box_spec(5, o): struct.pack("<3f", *v) for o, v in zip(
        drive.BOX_FIELDS, ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (mid[0] - 0.6, mid[1] - 0.6, -1.0), (1.2, 1.2, 2.0)))}
    held5.s.update(origin=(0.0, 0.0, 0.0), fa=0.0, l2={"phase": "walk", "walks": 1}, pending={
        "t0": 0, "n": 5, "from": (-0.03, -4.52, 0.0), "why": "volume 5"})
    at, aims = (-0.03, -4.52, 0.0), []
    for k in range(4):
        held5.level2(1.0 + k, 100 * (k + 1), reads5, at, (1.0, 0.0, 0.0))
        aims.append(tuple(round(x, 2) for x in held5.s["pending"]["target"][:2]))
        at = aims[-1] + (0.0,) if k < 2 else at
    assert aims[:3] == [drive.CONTROL_ROUND[0], drive.CONTROL_ROUND[1], mid], aims
    # the next level's volumes read while the tick is still the level before's: the drop to its opening scene is not
    # the play's start, the one at the scene's end is; a level read from its first ticks on has only the second
    for ticks, begins in (((7064, 7064, 1, 40, 6392, 3), 5), ((7064, 7066, 1, 40, 6392, 3), 5),
                          ((27, 60, 6401, 12), 3)):
        said = []
        opening = drive.Driver([].extend, lambda: "", said.append, ["x"], drive.parse_opts([]))
        for k, tick in enumerate(ticks):
            assert "play" not in opening.s, (ticks, k)
            opening.sample(10.0 + 2 * k, tick, {drive.VOLUMES: 52})
        assert opening.s.get("play") == 10.0 + 2 * begins and "the play begins (tick %d" % ticks[-1] in said[-1], said
    passed = [g for g, _ in driver.s["passed"]]
    assert passed == [27, 28, "device", 12, 13, 7, 8, 9, 10, 0, 15, 45, 16, 46, 2, 43, 42, 17, 41, 40, 39,
                      18, 24, 19, 20, 32, 34, 35, 4, 29, 21, 31, 26, 22], passed
    # a game that was going when volume 15 became a goal: a goal 45 counted within 60 ticks of
    # goal 0 is taken back, one counted later keeps its place with volume 15 put in before it
    for t45, want_goal, want_n in ((7010, 15, 10), (7900, 16, 12)):
        dm = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
        dm.s.update({"origin": (0.0, 0.0, 0.0), "fa": 0.0, "fa_settled": True, "max_tick": 8000, "play": 1.0,
                     "passed": [(g, 100 * k) for k, g in enumerate((27, 28, "device", 12, 13, 7, 8, 9, 10))] +
                     [(0, 7000), (45, t45)], "goal": 11})
        dm.play(9000.0, 8000, {}, None, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
        assert drive.GOALS[dm.s["goal"]] == want_goal and len(dm.s["passed"]) == want_n, dm.s["passed"]
    assert world.in13_early == 0, "inside volume 13 before global 37 read 0"
    assert "standing on the ramp" in text and "to the door from" in text
    odd = [l for l in sent if l != "+0 drop" and l not in held and not re.match(
        r"^\+\d+t? (stick left -?\d\.\d{3} -?\d\.\d{3}|stick left 0 0|stick left 0 1|press right-trigger 150t|"
        r"stick right -?[01]\.\d\d 0|stick right 0 -?0\.\d\d|stick right 0 0)$", l)]
    assert not odd, odd[:8]
    # the view on the floor in the stand on the ramp, and level again at its end
    assert re.search(r"the view tilted from 0 to -\d+ ", text) and re.search(r"tilted from -\d+ to .* \(wanted 0\)", text)
    # the view turned the way the walk goes, from goal 46 on only (the toy's look stick turns it 5 degrees a
    # tick), and the walk still reached every wait with it
    turns = [k for k, l in enumerate(sent) if l.startswith("+0 stick right") and not l.endswith(" 0 0")]
    assert len(turns) >= 5 and "look push x" not in text[:text.index("goal 16 done")], (len(turns), text[-2000:])
    # the reads the driver needs are all among its watches; the options
    for spec in (drive.PLACE, drive.FACING, drive.VOLUMES, drive.DEVICE_VALUE, drive.VITALITY, drive.global_spec(37),
                 drive.global_spec(36), drive.TEAM, drive.device_specs(445)[3], drive.device_specs(446)[3],
                 drive.box_spec(47, 0x30)):
        assert spec in drive.WATCHES, spec
    assert len(set(drive.WATCHES)) == len(drive.WATCHES)
    o = drive.parse_opts(["hold13_max=10", "stand13=1,2", "avoid=1,2,3/4,5,6", "hints=0"])
    assert o["hold13_max"] == 10 and o["stand13"] == (1.0, 2.0) and o["avoid"] == ((1, 2, 3), (4, 5, 6))
    # the retreat goes back along the trail walked with a full shield, 4 or more from where the shield fell,
    # and further back when the body still falls there
    out = []
    dr = drive.Driver(out.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
    for x in range(0, 11):
        dr.s["vit_now"] = (1.0, 1.0, 1.0, 1.0)
        assert not dr.shield(1.0, x * 10, (float(x), 0.0, 0.0), (1.0, 0.0, 0.0))
    dr.s["vit_now"] = (1.0, 1.0, 1.0, 0.3)
    assert dr.shield(2.0, 120, (10.5, 0.0, 0.0), (1.0, 0.0, 0.0))
    trail = dr.s["trail"]
    assert trail[dr.s["retreat_i"]][0] == 6.0 and [p[0] for p in dr.s["retreat_path"]] == [9.0, 8.0, 7.0, 6.0]
    assert out[-2] in ("+0 stick left 0.000 -1.000", "+0 stick left -0.000 -1.000"), out[-3:]
    dr.s.pop("pending")
    assert dr.shield(2.5, 200, (9.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and dr.s["retreat_path"][0][0] == 8.0
    for k, x in enumerate((8.0, 7.0)):
        dr.s.pop("pending")
        assert dr.shield(2.6 + k / 10, 220 + 20 * k, (x, 0.0, 0.0), (1.0, 0.0, 0.0))
    dr.s.pop("pending")
    dr.s["vit_now"] = (1.0, 1.0, 0.7, 0.0)
    assert dr.shield(3.0, 300, (6.0, 0.0, 0.0), (1.0, 0.0, 0.0))
    assert trail[dr.s["retreat_i"]][0] == 5.0 and [p[0] for p in dr.s["retreat_path"]] == [5.0], dr.s["retreat_path"]
    # a shield full again on the way back ends the retreat there, places left or not
    dr.s.pop("pending", None)
    dr.s["vit_now"] = (1.0, 1.0, 1.0, 1.0)
    assert not dr.shield(3.2, 320, (5.6, 0.0, 0.0), (1.0, 0.0, 0.0)) and "retreat" not in dr.s and (
        dr.s["return"][0][0] > 5.6)
    # places more than 1.0 above the unit (it fell off a ledge on the way back) are left out, both ways
    dr.s.update(retreat_path=[(5.0, 0.0, 1.3), (4.0, 0.0, 1.3), (3.0, 0.0, 0.8)], retreat_last=None)
    dr.s.pop("pending", None)
    assert dr.retreat_step(400, (6.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and [p[0] for p in dr.s["retreat_path"]] == [3.0]
    dr.s.update({"return": [(7.0, 0.0, 1.3), (8.0, 0.0, 1.3)], "return_from": 400})
    dr.s.pop("pending", None)
    assert not dr.returning(410, (6.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and "return" not in dr.s
    # the waits before volumes 2 and 17: for global 36 or device 416, and for devices 445 and
    # 446, each at most its option's ticks after the goal before; none where nothing of them is read
    dh = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
    dh.s["passed"] = [(46, 1000)]
    assert dh.hold(2, 1100) is None and dh.hold(17, 1100) is None and dh.hold(4, 1100) is None
    dh.s["g36"], dh.s["dev"] = 0, {416: 0.0, 445: 0.0, 446: None}
    assert "global 36" in dh.hold(2, 1100) and "445" in dh.hold(17, 1100)
    # (the walk goes on in the wait before volume 2, by its known way and no search, to the ramp's foot)
    dh.s.update({"origin": (0.0, 0.0, 0.0), "fa": 0.0})
    assert dh.hold_walk(2, (40.0, -38.0, -4.0)) and not dh.hold_walk(2, (34.0, -38.5, -6.0))
    assert not dh.hold_walk(17, (40.0, -38.0, -4.0))
    dh.s["search"] = {"goal": 2}
    assert not dh.hold_walk(2, (40.0, -38.0, -4.0))
    dh.s.pop("search")
    assert dh.hold(2, 1000 + drive.DEFAULTS["hold2_max"]) is None and dh.s["hold_open"] == 2
    dh.s.pop("hold_open")
    dh.s["g36"] = 1
    assert dh.hold(2, 1100) is None
    dh.s.pop("hold_open")
    dh.s["g36"], dh.s["dev"][416] = 0, 0.8
    assert dh.hold(2, 1100) is None
    dh.s.pop("hold_open")
    assert dh.hold(17, 1000 + drive.DEFAULTS["hold17_max"] - 1) and dh.hold(17, 1000 + drive.DEFAULTS["hold17_max"]) is None
    dh.s.pop("hold_open")
    dh.s["dev"][446] = 0.2
    assert dh.hold(17, 1100) is None and dh.s["hold_open"] == 17
    dh.s["dev"][446] = 0.0
    assert dh.hold(17, 1101) is None            # (once open, the walk goes on though the door shuts again)
    # a restored state: the first set back to a save stands only until the shield is full, a later one
    # restore_stand ticks more for each before it, and a shield falling under 0.7 ends the stand
    logr = []
    dr2 = drive.Driver(lambda l: None, lambda: "", logr.append, [], drive.parse_opts([]))
    dr2.s["origin"], dr2.s["fa"] = (0.0, 0.0, 0.0), 0.0
    dr2.s["vit_now"], dr2.s["restored"] = (1.0, 1.0, 1.0, 1.0), {"tick": 5000, "n": 1}
    assert not dr2.restored(1.0, 5001, (0.0, 0.0, 0.0)) and "restored" not in dr2.s
    dr2.s["vit_now"], dr2.s["restored"] = (1.0, 1.0, 1.0, 0.8), {"tick": 5000, "n": 1}
    assert dr2.restored(1.0, 5001, (0.0, 0.0, 0.0)) and dr2.restored(1.0, 5599, (0.0, 0.0, 0.0))
    assert not dr2.restored(1.0, 5600, (0.0, 0.0, 0.0))
    dr2.s["vit_now"], dr2.s["restored"] = (1.0, 1.0, 1.0, 1.0), {"tick": 5000, "n": 3}
    assert dr2.restored(1.0, 5001, (0.0, 0.0, 0.0)) and dr2.restored(1.0, 5299, (0.0, 0.0, 0.0))
    assert not dr2.restored(1.0, 5300, (0.0, 0.0, 0.0))
    dr2.s["restored"] = {"tick": 5000, "n": 3}
    assert dr2.restored(1.0, 5001, (0.0, 0.0, 0.0))
    dr2.s["vit_now"] = (1.0, 1.0, 1.0, 0.6)
    assert not dr2.restored(1.0, 5050, (0.0, 0.0, 0.0)) and "falling" in logr[-1]
    # lives lost quickly one after the other at one save: from the third on no stand, and a fight from farther off, before the
    # first hit; every fourth by the old rule
    foe = [(3, 95, 3, (11.0, 0.0, 0.0), 2, 2.0)]
    for quick, old_rule in ((0, True), (1, True), (2, False), (3, False), (4, False), (5, True), (6, False)):
        dr3 = drive.Driver(lambda l: None, lambda: "", lambda text: None, [], drive.parse_opts([]))
        dr3.s.update(origin=(0.0, 0.0, 0.0), fa=0.0, vit_now=(1.0, 1.0, 1.0, 1.0), restored={"tick": 5000, "n": 9}, quick=quick,
                     goal=drive.GOALS.index(31), actors=foe, team=1, fw_now=(1.0, 0.0, 0.0))
        assert dr3.fight(1.0, 5005, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)) != old_rule, quick
        dr3.s.pop("fight")
        assert dr3.restored(1.0, 5010, (0.0, 0.0, 0.0)) == old_rule, quick
    # (a life counts by its length: play() with a tick far below the highest seen)
    dr3.s.update(play=0.0, passed=[], goal=0, moved_once=True, fa_settled=True, goals15=True, fixed=None)
    for before_, tick_, want_ in ((9000, 5000, 0), (5300, 5001, 1), (5250, 5000, 2), (5900, 5002, 0), (5100, 5000, 1)):
        dr3.s["max_tick"] = before_
        dr3.play(10.0, tick_, {}, None, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
        assert dr3.s["quick"] == want_, (before_, tick_, dr3.s["quick"])
    # the actors read: those in use with a unit, by squad and team, the nearest to the log
    loga = []
    da = drive.Driver(lambda l: None, lambda: "", loga.append, [], drive.parse_opts([]))
    ra = {drive.TEAM: 1}
    for i, (salt, squad, team, place) in enumerate(((0x8001, 60, 3, (4.0, 3.0, 1.0)), (0, 61, 2, (1.0, 0.0, 0.0)),
                                                    (0x8003, 61, 2, (0.0, -2.0, 0.0)))):
        sp = drive.actor_specs(i)
        ra[sp[0]], ra[sp[2]], ra[sp[4]], ra[sp[3]] = salt, 0x40000 | squad, team, struct.pack("<3f", *place)
    got = da.actors(1.0, 300, ra, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
    assert [(a[0], a[1], a[2]) for a in got] == [(0, 60, 3), (2, 61, 2)] and da.s["team"] == 1, got
    assert "2 read (own team 1; by team 2: 1, 3: 1)" in loga[-1] and "squad 61 team 2 2.0 away at -90 degrees" in \
        loga[-1] and "squad 60 team 3 5.1 away at +37 degrees, +1.0 high" in loga[-1], loga
    assert all(w in drive.WATCHES for i in range(drive.ACTORS_WATCHED) for w in drive.actor_specs(i))
    # (a hit is any drop of the shield, and of the body with the shield gone; a rising shield is none)
    for k, (body_, shield_, hit_) in enumerate((
            (1.0, 0.25, False), (1.0, 0.24, True), (1.0, 0.0, True), (0.99, 0.0, True),
                                                (0.99, 0.0, False), (1.0, 0.3, False))):
        da.s["vit_now"] = (30.0, 70.0, body_, shield_)
        da.actors(1.1, 400 + 10 * k, ra, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
        assert (da.s.get("hit_at") == 400 + 10 * k) == hit_, k
    # the fight: no fight without a hit or an enemy very near; then the walk's steps dropped, a look push
    # to the side the enemy is on, the trigger once the view is on it and no friend is in the line, the
    # stick's rate learned from what a push turned, and its end when no enemy is near
    sentf, logf = [], []
    df = drive.Driver(sentf.extend, lambda: "", logf.append, [], drive.parse_opts([]))
    df.s["origin"], df.s["fa"], df.s["team"] = (0.0, 0.0, 0.0), 0.0, 1
    far_box = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (30.0, 30.0, -1.0), (2.0, 2.0, 2.0))
    far_box_2 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (22.0, -44.0, -7.0), (3.0, 3.0, 2.0))
    df.s["actors"] = [(0, 60, 3, (0.0, 6.0, 0.25)), (1, 61, 2, (3.0, 0.0, 0.0))]
    here, ahead = (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)
    assert not df.fight(1.0, 100, here, ahead) and not sentf       # (not hit, and none within fight_near)
    assert df.enemy(3) and not df.enemy(2) and not df.enemy(1)
    df.s["hit_at"], df.s["pending"] = 95, {"t0": 90, "n": 60}
    assert df.fight(2.0, 110, here, ahead) and "pending" not in df.s
    assert sentf[:3] == ["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"], sentf
    # 90 degrees left: a long push for four fifths of it at the 5 degrees a tick it begins with
    assert sentf[3] == "+0 stick right -0.75 0" and sentf[4] == "+14t stick right 0 0", sentf
    assert df.fight(2.5, 115, here, ahead) and len(sentf) == 5      # (the push not over yet)
    left60 = (0.5, math.sqrt(0.75), 0.0)
    assert df.fight(3.0, 127, here, left60)                        # the push turned 60 degrees in 14 ticks
    assert abs(df.s["fight"]["rate"]["xlong"] - (0.5 * 5.0 + 0.5 * 60.0 / 14)) < 0.01, df.s["fight"]["rate"]
    # (three quarters again where half deflection would not turn 0.6 of the way in one push)
    assert sentf[5] == "+0 stick right -0.75 0" and "press" not in " ".join(sentf), sentf
    del sentf[:]
    df.s["fight"].pop("push")
    assert df.fight(4.0, 140, here, (0.0, 1.0, 0.0))                 # the view on it: the trigger
    assert sentf == ["+0 press right-trigger 15t"], sentf
    del sentf[:]
    df.s["actors"].append((2, 61, 2, (0.0, 3.0, 0.0)))              # a friend in the line: no trigger
    assert df.fight(5.0, 150, here, (0.0, 1.0, 0.0)) and not sentf, sentf
    df.s["actors"] = [(1, 61, 2, (3.0, 0.0, 0.0))]
    for k in range(3):
        on = df.fight(6.0 + k, 160 + 10 * k, here, (0.0, 1.0, 0.0))
    assert not on and sentf[-1] == "+0 stick right 0 0" and "the fight ends (no enemy near)" in logf[-1], (sentf, logf[-1])
    assert not df.fight(9.0, 200, here, ahead)
    # the rest after a fight: not cut short by an enemy 3.5 away alone, but by a hit since the fight's end
    df.s["actors"] = [(0, 60, 3, (0.0, 3.5, 0.25))]
    assert df.s["fight"]["rest_until"] == 180 + 200 and not df.fight(9.5, 210, here, ahead)
    df.s["hit_at"] = 215
    assert df.fight(9.6, 220, here, ahead) and "a fight begins" in logf[-2], logf[-2:]
    df.fight_end(230, "the test")
    # a fight of a later game time (the level set back since): its ticks are dropped, its rates kept
    df.s["actors"] = [(0, 60, 3, (0.0, 6.0, 0.25))]
    df.s["fight"].update({"on": True, "since": 5000, "push": {"t0": 5040, "n": 8}, "said": 5040})
    df.s["hit_at"], rates = 5050, dict(df.s["fight"]["rate"])
    assert not df.fight(9.65, 240, here, ahead) and df.s["fight"]["rate"] == rates and "hit_at" not in df.s
    assert "on" not in df.s["fight"] and "push" not in df.s["fight"] and sentf[-1] == "+0 stick right 0 0"
    # at a retreat's end, still hit: shield() says it stands there, and a fight with stand set begins
    # though the rest after the last fight is not over
    df.s["vit_now"], df.s["retreat"], df.s["retreat_path"] = (1.0, 1.0, 1.0, 0.3), 250, []
    assert df.shield(9.66, 260, here, ahead) and df.s["retreat_stood"] == 260
    df.s["actors"] = [(0, 60, 3, (0.0, 6.0, 0.25))]
    df.s["hit_at"], df.s["fight"]["rest_until"] = 255, 900
    assert not df.fight(9.67, 260, here, ahead) and df.fight(9.67, 260, here, ahead, True)
    df.fight_end(270, "the test")
    for k in ("retreat", "retreat_path", "retreat_stood", "vit_now", "trail", "trail_full"):
        df.s.pop(k, None)
    # the last target is kept while no other is much nearer; one 2.0 away is taken before it at 7.0
    df.s["actors"] = [(0, 60, 3, (7.0, 0.0, 0.25)), (5, 62, 3, (6.0, 1.0, 0.25))]
    df.s["hit_at"], df.s["fight"]["rest_until"], df.s["fight"]["target"] = 295, 0, 0
    assert df.fight(9.7, 300, here, ahead) and df.s["fight"]["target"] == 0
    df.s["actors"].append((6, 62, 3, (-2.5, 0.0, 0.25)))
    df.s["fight"].pop("push", None)
    assert df.fight(9.8, 310, here, ahead) and df.s["fight"]["target"] == 6
    df.fight_end(320, "the test")
    # a push that goes the other way twice turns the stick's sign over
    df.s["actors"] = [(0, 60, 3, (0.0, 6.0, 0.25))]
    df.s["hit_at"], df.s["fight"]["rest_until"] = 990, 0
    df.s["actors"] = [(0, 60, 3, (6.0, 4.0, 0.25))]                 # 34 degrees left
    assert df.fight(10.0, 1000, here, ahead) and sentf[-2] == "+0 stick right -0.75 0", sentf[-3:]
    right10 = (math.cos(math.radians(10)), -math.sin(math.radians(10)), 0.0)
    assert df.fight(11.0, 1012, here, right10) and df.s["fight"]["sign"]["x"] == -1.0
    right15 = (math.cos(math.radians(15)), -math.sin(math.radians(15)), 0.0)
    assert df.fight(12.0, 1024, here, right15) and df.s["fight"]["sign"]["x"] == 1.0
    assert sentf[-2] == "+0 stick right 0.75 0", sentf[-3:]
    df.fight_end(1030, "the test")
    assert drive.parse_opts(["friends=2,5", "fight=0"])["friends"] == "2,5"
    # a wide turn: one long push, let go early when a sample reads the view near its end; a turn
    # past the back is read as one; what it taught is kept apart from the short pushes' rate
    def at(deg, up=0.0):
        return (math.cos(math.radians(deg)), math.sin(math.radians(deg)), math.tan(math.radians(up)))

    def fighter(actors, **opts):
        sent_, log_ = [], []
        d_ = drive.Driver(sent_.extend, lambda: "", log_.append, [], drive.parse_opts(
            ["%s=%s" % kv for kv in opts.items()]))
        d_.s["origin"], d_.s["fa"], d_.s["team"], d_.s["actors"] = (0.0, 0.0, 0.0), 0.0, 1, actors
        d_.s["goal"] = 0
        return d_, sent_, log_

    dl, sentl, logl = fighter([(0, 60, 3, (-3.5, 0.3, 0.25))])
    assert dl.fight(1.0, 1000, here, ahead) and sentl[3:] == ["+0 stick right -0.75 0", "+28t stick right 0 0"], sentl
    del sentl[:]
    assert dl.fight(1.2, 1010, here, at(60)) and not sentl          # (60 of 175 degrees: it goes on)
    assert dl.fight(1.4, 1020, here, at(-178))                      # 182: past the back, let go at once
    assert sentl[:3] == ["+0 drop", "+0 stick right 0 0", "+0 stick left 0 0"], sentl
    assert "turned +182.0 degrees" in logl[-2] + logl[-1] and "ended early" in "".join(logl), logl[-2:]
    assert dl.s["fight"]["rate"]["xlong"] == 0.5 * 5.0 + 0.5 * 182.0 / 20 and dl.s["fight"]["rate"]["x0.75"] == 3.5
    # a step back from an enemy nearer than step_away while the view turns, to the side after one that moved
    # nothing; the lines in the order of their ticks
    ds, sents, logs = fighter([(0, 60, 3, (-1.5, 0.0, 0.25))])
    assert ds.fight(1.0, 1000, here, ahead)
    assert [l for l in sents[3:] if "left" in l] == ["+0 stick left -0.000 1.000", "+10t stick left 0 0"], sents
    assert sents[-1] == "+19t stick right 0 0" and ds.s["fight"]["step"]["t0"] == 1000, sents
    del sents[:]
    assert ds.fight(1.1, 1032, here, at(150)) and ds.s["fight"]["blocked"] == 1
    assert any(l.startswith("+0 stick left") for l in sents), sents
    ds.fight_end(1040, "the test")
    assert sents[-2:] == ["+0 stick right 0 0", "+0 stick left 0 0"], sents
    # a retreat that begins as the shield ends the fight keeps its own push
    assert ds.fight(1.2, 1300, here, at(150)) and "step" in ds.s["fight"]
    ds.fight_end(1301, "the shield is low")
    assert sents[-1] == "+0 stick right 0 0", sents
    # a blow at one in reach and in front, once in 25 ticks, bursts between; no step back with step_away 0
    dm, sentm, logm = fighter([(0, 60, 3, (1.0, 0.0, 0.25))], step_away=0)
    assert dm.fight(1.0, 1000, here, ahead) and sentm[3:] == ["+0 press b-button 4t"], sentm
    assert dm.fight(1.1, 1010, here, ahead) and sentm[4:] == ["+0 press right-trigger 15t"], sentm
    assert dm.fight(1.2, 1026, here, ahead) and sentm[5:] == ["+0 press b-button 4t"], sentm
    # a friend in the line of fire: no trigger, and after 30 ticks a step to one side, to the other when it
    # moved nothing
    da, senta, loga = fighter([(0, 60, 3, (6.0, 0.0, 0.25)), (1, 20, 2, (2.5, 0.0, 0.25))])
    da.s["hit_at"] = 1000
    for k in (1000, 1016, 1031):
        assert da.fight(1.0, k, here, ahead)
    assert senta[3:] == ["+0 stick left 1 0", "+10t stick left 0 0"], senta
    assert da.fight(1.0, 1042, here, ahead) and da.fight(1.0, 1048, here, ahead)
    assert senta[5:] == ["+0 stick left -1 0", "+10t stick left 0 0"], senta
    # a fight that does no harm ends after 150 ticks: not with an enemy close, nor with the shield under 0.8
    for away, vit, ends in ((3.0, 1.0, True), (3.0, 0.7, False), (2.0, 1.0, False)):
        dw, sentw, logw = fighter([(0, 60, 3, (away, 0.0, 0.25))])
        dw.s["vit_now"], dw.s["hit_at"] = (30.0, 70.0, 1.0, vit), 1000
        assert dw.fight(1.0, 1000, here, ahead) and dw.fight(1.0, 1149, here, ahead)
        assert dw.fight(1.0, 1150, here, ahead) != ends and ("the shield holds" in logw[-1]) == ends, logw[-2:]
    # nor while the bursts take from the enemy
    dw, sentw, logw = fighter([(0, 60, 3, (3.0, 0.0, 0.25), 3, 2.0)])
    dw.s["vit_now"], dw.s["hit_at"] = (30.0, 70.0, 1.0, 1.0), 1000
    for k, left_ in ((1000, 2.0), (1100, 1.8), (1200, 1.8), (1249, 1.8)):
        dw.s["actors"] = [(0, 60, 3, (3.0, 0.0, 0.25), 3, left_)]
        assert dw.fight(1.0, k, here, ahead), (k, logw[-1])
    assert not dw.fight(1.0, 1250, here, ahead) and "the shield holds" in logw[-1], logw[-1]
    # but not on the way to volumes 45 and 46, whose waits end with the enemies beaten: a fight from 6 away there
    dw, sentw, logw = fighter([(0, 60, 3, (5.5, 0.0, 0.25))])
    dw.s["vit_now"], dw.s["goal"] = (30.0, 70.0, 1.0, 1.0), drive.GOALS.index(45)
    assert dw.fight(1.0, 1000, here, ahead) and dw.fight(1.0, 1149, here, ahead) and dw.fight(1.0, 1300, here, ahead)
    # the rest after a fight is over at once with an enemy within 3, hit or not
    for away, on_ in ((2.8, True), (3.8, False)):
        dc, sentc, logc = fighter([(0, 60, 3, (away, 0.0, 0.25))])
        dc.s["fight"] = {"on": True, "since": 900, "bursts": 0, "pushes": 0, "rate": {}, "sign": {"x": 1.0, "y": 1.0}}
        dc.look_state()
        dc.fight_end(1000, "the test")
        assert dc.fight(1.0, 1050, here, ahead) == on_, logc[-2:]
    # an enemy that stands still under eight full bursts and hits nothing is left alone while it stays there
    dy, senty, logy = fighter([(0, 60, 3, (3.0, 0.0, 0.25))], swap_bursts=0)
    dy.s["goal"] = drive.GOALS.index(45)
    for k in range(8):
        assert dy.fight(1.0, 1000 + 16 * k, here, ahead)
    assert dy.fight(1.0, 1128, here, ahead) and "left alone" in logy[-1], logy[-2:]
    n_ = len(senty)
    for k in range(3):
        dy.fight(1.0, 1140 + 10 * k, here, ahead)
    assert not dy.s["fight"]["on"] and not any("trigger" in l for l in senty[n_:]), senty[n_:]
    assert not dy.fight(1.0, 1500, here, ahead)
    dy.s["actors"] = [(0, 60, 3, (3.0, 1.0, 0.25))]
    assert dy.fight(1.0, 1510, here, ahead)
    # two enemies together: a grenade at them, once in 90 ticks; none with a friend beside them
    two = [(0, 60, 3, (4.0, 0.0, 0.25)), (3, 60, 3, (5.0, 0.5, 0.25))]
    for more, throws in (([], 1), ([(1, 20, 2, (4.5, 1.5, 0.25))], 0)):
        dgr, sentgr, loggr = fighter(two + more)
        dgr.s["hit_at"] = 1000
        for k in range(4):
            assert dgr.fight(1.0, 1000 + 16 * k, here, ahead)
        assert sum("press left-trigger 4t" in l for l in sentgr) == throws, (more, sentgr)
    # one that stands after four full bursts: up to it, and a blow when in reach
    dch, sentch, logch = fighter([(0, 60, 3, (3.0, 0.0, 0.25))])
    dch.s["vit_now"], dch.s["hit_at"] = (30.0, 70.0, 1.0, 1.0), 1050
    for k in range(5):
        assert dch.fight(1.0, 1000 + 16 * k, here, ahead)
    assert any(l == "+0 stick left -0.000 1.000" for l in sentch) and "up to it" in " ".join(logch), sentch
    dch.s["actors"] = [(0, 60, 3, (1.2, 0.0, 0.25))]
    assert dch.fight(1.0, 1080, here, ahead) and "+0 press b-button 4t" in sentch, sentch[-4:]
    # with both weapons read dry it goes up at once; not with rounds in one, nor with a taken weapon that may still fire
    for left_, fresh_, goes_ in (((0, 0), None, True), ((0, 12), None, False), ((9, 0), None, False),
                                 ((0, 0), 5, False)):
        dch, sentch, logch = fighter([(0, 60, 3, (3.0, 0.0, 0.25))])
        dch.s.update({"vit_now": (30.0, 70.0, 1.0, 1.0), "hit_at": 1000, "rounds": left_, "weapon": 5, "fresh": fresh_})
        assert dch.fight(1.0, 1000, here, ahead)
        assert ("both weapons dry" in " ".join(logch)) == goes_ == ("+0 stick left -0.000 1.000" in sentch), (
            left_, sentch)
    # a view far up or down comes level by the faster push before the fight's own small ones, and no trigger yet
    dt, sentt, logt = fighter([(0, 60, 3, (3.0, 0.0, 0.25))])
    up = (math.cos(math.radians(50)), 0.0, math.sin(math.radians(50)))
    assert dt.fight(1.0, 1000, here, up) and sentt[3:] == ["+0 stick right 0 -0.75", "+10t stick right 0 0"], sentt
    assert dt.fight(1.1, 1005, here, up) and len(sentt) == 5, sentt
    assert dt.fight(1.2, 1013, here, ahead) and "tilt" not in dt.s and sentt[5:] == ["+0 press right-trigger 15t"], sentt
    # an enemy above, under fire: the fight's push up is left to it, not taken back by the level view a hit
    # asks for after a stand (a run stood 200 ticks between the two)
    da, senta, loga = fighter([(0, 62, 3, (2.4, 0.0, 2.55))])
    assert da.fight(1.0, 1000, here, ahead) and senta[3] == "+0 stick right 0 0.75", senta
    for k in range(1, 4):
        da.s["hit_at"] = 1000 + 16 * k
        assert da.fight(1.0 + k, 1000 + 16 * k, here, (math.cos(math.radians(40)), 0.0, math.sin(math.radians(40))))
    assert not any("stick right 0 -0" in l for l in senta) and "+0 press right-trigger 15t" in senta, senta
    # on the way to volume 42 one 2.4 above is walked past, one on the same floor fought; and a blow is not
    # gone up to one out of reach above
    for goal, height, fights in ((42, 2.4, False), (42, 0.25, True), (43, 2.4, True)):
        dd_, sentd, logd = fighter([(0, 62, 3, (2.4, 0.0, height))])
        dd_.s["goal"], dd_.s["hit_at"], dd_.s["vit_now"] = drive.GOALS.index(goal), 1000, (30.0, 70.0, 1.0, 1.0)
        dd_.s["dev"] = {445: 1.0}
        assert bool(dd_.fight(1.0, 1000, here, ahead)) == fights, (goal, height)
        for k in range(1, 7):
            dd_.fight(1.0, 1000 + 16 * k, here, (math.cos(math.radians(42)), 0.0, math.sin(math.radians(42)))
                      if height > 1.0 else ahead)
        assert ("up to it" in " ".join(logd)) == (height < 1.0), (goal, height, logd)
    # what an enemy sees of the unit: its references walked to the one whose object is the unit
    rf = {drive.UNIT_INDEX: 0xe1230007 - (1 << 32)}
    rf.update((w, 0xe2000010 + k) for k, w in enumerate(w for w in drive.sight_specs(4) if w.startswith("p4r")))
    for k, (what, state) in enumerate(((0xe1000003, 0x02000003), (0xe1230007, 0x01000003), (0xffffffff, 0))):
        rf["g_prop_references->0x44->0x20+[p4r%d&0xffff]*60" % k] = what
        rf["g_prop_references->0x44->0x24+[p4r%d&0xffff]*60" % k] = state
    assert drive.sight(rf, 4) == 1 and drive.sight(rf, 5) is None and drive.sight({}, 4) is None
    rf["g_prop_references->0x44->0x24+[p4r1&0xffff]*60"] = 0x00000003
    assert drive.sight(rf, 4) == 0
    # (a chain that ends without the unit: the actor knows nothing of it; one that begins at none: of nothing)
    rf[drive.sight_specs(4)[3]] = 0xffffffff
    assert drive.sight(rf, 4) == -1
    rf[drive.sight_specs(4)[0]] = 0xffffffff
    assert drive.sight(rf, 4) == -1
    rf[drive.UNIT_INDEX] = 0xffffffff
    assert drive.sight(rf, 4) is None
    assert all(w in drive.WATCHES for w in drive.sight_specs(0) + drive.sight_specs(drive.ACTORS_WATCHED - 1))
    assert all(w.split("=")[-1] in " ".join(drive.sight_specs(4)) for w in rf if "p4r" in w)
    # the rounds of the weapon in hand and of the others; a dry one is changed for one with rounds,
    # once in 60 ticks, and not for another dry one
    rw = {drive.HELD: 0x0001}
    for i, (handle, both) in enumerate(((0xe1000003, 0x0024006c), (0xe1000004, 0), (0xffffffff, 0x00090009), (0xe1000005, 7))):
        rw.update(zip(drive.weapon_specs(i), (handle, both)))
    assert drive.rounds(rw) == (0, 0x24 + 0x6c) and drive.rounds({}) == (None, None)
    rw[drive.HELD] = 0x0100
    assert drive.rounds(rw) == (0x24 + 0x6c, 7) and all(w in drive.WATCHES for w in rw)
    # an energy weapon has no rounds: what is left of its charge counts in hundredths once some is spent
    rw[drive.HELD], charge_ = 0x0001, drive.weapon_specs(1)[2]
    for spent_, left_ in ((0.0, 0), (0.25, 75), (0.97, 3), (0.99, 0), (1.0, 0), (None, 0)):
        for as_ in (spent_, spent_ if spent_ is None else struct.pack("<f", spent_)):       # (link.py gives its four bytes)
            rw[charge_] = as_
            assert drive.rounds(rw) == (left_, 0x24 + 0x6c), (as_, drive.rounds(rw))
    # (a full one too, once its definition is read to have no magazine; a dry weapon with one stays dry)
    # (or a magazine that holds no rounds: the weapon a run took on the fifth level's platform)
    for spent_, (holds_, most_), left_ in ((0.0, (0, None), 100), (0.0, (1, 36), 0), (0.0, (1, 0), 100), (0.25, (0, None), 75), (1.0, (0, None), 0),
                                           (None, (0, None), 0)):
        rw.update(zip(drive.magazine_specs(1)[1:], (holds_, most_)))
        rw[charge_] = spent_ if spent_ is None else struct.pack("<f", spent_)
        assert drive.rounds(rw) == (left_, 0x24 + 0x6c), (spent_, holds_, drive.rounds(rw))
    assert all(w in drive.WATCHES for i in range(4) for w in drive.magazine_specs(i))
    rw.update({drive.HELD: 0x0100, charge_: 0.25})
    assert drive.rounds(rw) == (0x24 + 0x6c, 75) and charge_ in drive.WATCHES
    for have, swaps in (((0, 40), 1), ((0, 0), 0), ((5, 40), 0), ((None, None), 0)):
        dw_, sentw_, logw_ = fighter([(0, 62, 3, (3.0, 0.0, 0.25), 1)])
        dw_.s["rounds"] = have
        for k in range(4):
            dw_.fight(1.0, 1000 + 8 * k, here, ahead)
        assert sum("y-button" in l for l in sentw_) == swaps, (have, sentw_)
    # both weapons dry: to where the last enemy fell and the action button held there; taken when the weapon in
    # hand is another, which then counts as good for 40 bursts though it reads no round; else three tries
    assert drive.weapon_held(rw) == 0xe1000003 and drive.weapon_held({}) is None
    for takes in (True, False):
        dg_, sentg_, logg_ = fighter([(0, 62, 3, (3.0, 0.0, 0.0), 1)])
        dg_.s.update({"rounds": (0, 0), "weapon": 5})
        assert dg_.fight(1.0, 1000, here, ahead) and not dg_.s.get("fallen")
        dg_.s["actors"] = []
        dg_.fight(1.0, 1030, here, ahead)
        assert dg_.s.get("fallen") == [((3.0, 0.0, 0.0), 1030)], (dg_.s.get("fallen"), dg_.s["fight"], logg_)
        assert dg_.take(1032, here, ahead) and dg_.s["pending"]["target"] == (3.0, 0.0), dg_.s["pending"]
        at_, now_ = (2.9, 0.0, 0.0), 1100
        assert dg_.take(now_, at_, ahead) and sentg_[-1] == "+0 press x-button 30t", sentg_[-2:]
        if takes:
            dg_.s["weapon"] = 6
            assert not dg_.take(1141, at_, ahead) and "a weapon taken" in logg_[-1] and not dg_.dry(), logg_[-1]
            dg_.s["fresh_bursts"] = 9
            assert not dg_.dry()
            dg_.s["fresh_bursts"] = 10
            assert dg_.dry()
        else:
            while dg_.s.get("take") and now_ < 3000:
                now_ += 50
                dg_.take(now_, at_, ahead)
            assert sum("x-button" in l for l in sentg_) == 3 and "no weapon taken" in logg_[-1], (sentg_, logg_[-1])
            assert not dg_.take(now_ + 1, at_, ahead), "a second place where none fell"
    # only the second dry and few rounds in the first: the dry one is taken into the hand before the
    # action button, which changes the weapon in hand; with many rounds left, or a second that has some, nothing
    for have_, takes_ in (((30, 0), True), ((61, 0), False), ((30, 5), False), ((None, None), False)):
        dg_, sentg_, logg_ = fighter([])
        dg_.s.update({"rounds": have_, "weapon": 5, "fallen": [((2.9, 0.1, 0.0), 900)], "actors": []})
        dg_.s.update({"vit_now": (30.0, 70.0, 1.0, 0.4), "hit_at": 700})
        assert not dg_.take(1000, (2.9, 0.0, 0.0), ahead), "with the shield down"
        dg_.s.update({"vit_now": (30.0, 70.0, 1.0, 1.0), "hit_at": 900})
        assert not dg_.take(1000, (2.9, 0.0, 0.0), ahead), "just hit"
        dg_.s["hit_at"] = 700
        assert dg_.take(1000, (2.9, 0.0, 0.0), ahead) == takes_, have_
        if takes_:
            assert sentg_[-1] == "+0 press y-button 4t" and "the second weapon is dry" in logg_[-1], (sentg_, logg_)
            assert dg_.take(1030, (2.9, 0.0, 0.0), ahead) and sentg_[-1] == "+0 press y-button 4t", sentg_
            dg_.s.update({"rounds": (0, 30), "weapon": 6})
            assert dg_.take(1041, (2.9, 0.0, 0.0), ahead) and sentg_[-1] == "+0 press x-button 30t", sentg_
            dg_.s.update({"rounds": (0, 30), "weapon": 7})
            assert not dg_.take(1082, (2.9, 0.0, 0.0), ahead) and "a weapon taken" in logg_[-1], logg_
            assert sum("y-button" in l for l in sentg_) == 1, sentg_
    # on board of the fifth level's platform the second weapon that bursts is changed for a fallen enemy's, whatever the
    # first one has left, once; elsewhere, or with the other one in hand, nothing is
    for more_, takes_ in (({}, True), ({"on_deck": None}, False), ({"weapon": 9}, False), ({"blast": -1}, False)):
        dg_, sentg_, logg_ = fighter([])
        dg_.s.update({"rounds": (96, 8), "weapon": 5, "blast": 9, "on_deck": 500, "fronts": 3, "due": 3, "actors": [],
                      "fallen": [((2.9, 0.1, 0.0), 900)], "vit_now": (30.0, 70.0, 1.0, 1.0), "hit_at": 700}, **more_)
        assert dg_.take(1000, (2.9, 0.0, 0.0), ahead) == takes_, more_
        assert dg_.s["due"] == (4 if takes_ else 3), "back to the stand after it"
        if takes_:
            assert sentg_[-1] == "+0 press y-button 4t" and "bursts" in logg_[-1], (sentg_, logg_)
            dg_.s.update({"rounds": (8, 96), "weapon": 9})
            assert dg_.take(1041, (2.9, 0.0, 0.0), ahead) and sentg_[-1] == "+0 press x-button 30t", sentg_
            dg_.s.update({"rounds": (100, 96), "weapon": 7, "fallen": [((2.9, 0.1, 0.0), 900)]})
            assert not dg_.take(1082, (2.9, 0.0, 0.0), ahead) and dg_.s["blast"] == -1, logg_
            assert not dg_.take(1083, (2.9, 0.0, 0.0), ahead), "a second one for nothing"
    # none past an edge of the third level: a run walked off it for one whose owner was read as he fell
    for place_, more_, takes_ in (((50.6, -81.1, -2.2), {}, False), ((50.6, -81.1, -2.2), {"fourth": True}, True),
                                  ((47.5, -78.5, -2.0), {}, True)):
        dg_, sentg_, logg_ = fighter([])
        dg_.s.update({"rounds": (0, 0), "weapon": 5, "fallen": [(place_, 900)], "actors": [], "origin": (0.0, 0.0, 0.0),
                      "fa": 0.0, "goal": drive.GOALS.index(35), "vit_now": (30.0, 70.0, 1.0, 1.0)}, **more_)
        assert dg_.take(1000, (48.5, -80.1, -2.0), ahead) == takes_, (place_, more_, logg_)
    # and none on the gangway to the seventh level's lift, 1.9 wide over the shaft
    for place_, takes_ in (((0.1, 88.8, 52.0), False), ((-0.4, 90.0, 52.0), False), ((0.4, 91.6, 52.0), True)):
        dg_, sentg_, logg_ = fighter([])
        dg_.s.update({"rounds": (0, 0), "weapon": 5, "fallen": [(place_, 900)], "actors": [], "origin": (0.0, 0.0, 0.0), "fourth": True,
                      "sixth": True, "seventh": True, "fa": 0.0, "goal": 0, "vit_now": (30.0, 70.0, 1.0, 1.0)})
        assert dg_.take(1000, (0.4, 92.6, 52.0), ahead) == takes_, (place_, logg_)
    # low on rounds near weapons the level keeps: by the way's places to them, the dry weapon into the hand,
    # the action button; each place once until the level is set back, none with many rounds, far off or under fire
    dg_, sentg_, logg_ = fighter([])
    dg_.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5), "goal": drive.GOALS.index(41),
                  "rounds": (30, 0), "weapon": 5, "vit_now": (30.0, 70.0, 1.0, 1.0), "fallen": []})

    def world_(q):
        return dg_.unframe(q) + (q[2] + 7.01,)
    door_, rack_ = world_((19.75, -45.49, -4.0)), world_(drive.RACK_17[-1])
    for more_, at_ in (({"rounds": (170, 40)}, door_), ({"hit_at": 950}, door_),
                       ({"vit_now": (30.0, 70.0, 1.0, 0.5)}, door_),
                       ({}, world_((28.6, -45.49, -4.0))), ({}, world_((19.75, -45.49, -5.4)))):
        kept_ = dict(dg_.s)
        dg_.s.update(more_)
        assert not dg_.take(1000, at_, ahead), (more_, at_)
        dg_.s = kept_
    assert dg_.take(1000, door_, ahead) and "30 rounds left: to the weapons kept at (+18.58 -42.70" in logg_[-1], logg_
    # (broken off by a fight of 900 ticks before the unit is there: gone to again)
    assert dg_.take(1950, door_, ahead) and "30 rounds left: to the weapons kept at (+18.58 -42.70" in logg_[-1], logg_
    assert dg_.s["take"]["t0"] == 1950
    dg_.s.pop("take")
    dg_.s.pop("arms")
    dg_.s.pop("pending", None)
    # (none left at all: with the shield half down too, once nothing has hit it for 60 ticks; from volume 40's side
    # by the way back through the doorway, and each rack of the rows once)
    for hit_, goes_ in ((960, False), (930, True)):
        kept_ = dict(dg_.s, arms={})
        dg_.s.update({"rounds": (0, 0), "vit_now": (30.0, 70.0, 1.0, 0.5), "hit_at": hit_})
        assert dg_.take(1000, door_, ahead) == goes_, (hit_, logg_)
        dg_.s = kept_
    ends_ = set()
    for now_ in range(1000, 1008):
        way_ = dg_.arms(now_, world_((28.4, -56.9, -4.0)))
        if way_:
            ends_.add(tuple(way_[-1]))
            assert math.dist(way_[0][:2], world_((27.0, -57.1, -4.0))[:2]) < 0.01, way_
    assert len(ends_) == 7 and way_ is None, ends_
    dg_.s.update({"arms": {}, "rounds": (100, 0)})
    assert dg_.arms(1010, world_((28.4, -56.9, -4.0))) is None and dg_.arms(1010, door_), "a long way with rounds left"
    dg_.s.update({"arms": {}, "rounds": (30, 0)})
    assert dg_.take(1000, door_, ahead)
    now_, at_, went_ = 1000, door_, []
    while now_ < 1400 and not any("x-button" in l for l in sentg_):
        if dg_.s.get("pending"):
            at_ = dg_.s["pending"]["target"] + (
                at_[2],) if len(dg_.s["pending"]["target"]) == 2 else dg_.s["pending"]["target"]
            went_.append(tuple(round(x, 2) for x in dg_.frame(at_)[:2]))
        now_ += 45
        dg_.take(now_, at_, ahead)
    assert went_ == [q[:2] for q in drive.RACK_17], went_
    assert [l.split()[2] for l in sentg_ if "button" in l] == ["y-button", "x-button"], sentg_
    dg_.s.update({"rounds": (240, 30), "weapon": 8})
    assert not dg_.take(now_ + 41, rack_, ahead) and "a weapon taken" in logg_[-1] and not dg_.s.get("take"), logg_
    # (and back by the places it came by)
    assert [q[:2] for q in dg_.s["return"]] == [world_(q)[:2] for q in drive.RACK_17[1::-1]], dg_.s.get("return")
    dg_.s.pop("return")
    dg_.s["rounds"] = (20, 30)
    assert dg_.take(3000, rack_, ahead) and "+18.50 -41.50" in logg_[-1], logg_
    dg_.s.pop("take")
    for now_ in range(3100, 3105):
        assert dg_.arms(now_, rack_), dg_.s["arms"]
    assert not dg_.take(3110, rack_, ahead) and dg_.take(990, rack_, ahead), "again after a set back"
    # (the line back from the row's last rack is the whole of it, wherever the unit came to it from)
    dg_.s["arms"] = {drive.ROWS_17[0][-1]: 1000, drive.ROWS_17[1][-1]: 1000}
    assert len(dg_.arms(1010, world_((18.5, -41.4, -4.0)))) == 2
    assert [q[:2] for q in dg_.s["arms_back"]] == [world_(q)[:2] for q in drive.ROWS_17[2][-2::-1]], dg_.s["arms_back"]
    # (from inside the room by the doorway, and never through the wall to the other row)
    dg_.s.update({"take": None, "arms": {}})
    got_ = dg_.arms(1000, world_((23.0, -45.5, -4.0)))
    assert len(got_) == 6 and math.dist(got_[-1], rack_) < 0.001, got_
    assert math.dist(got_[0], world_(drive.DOOR_17[0])) < 0.001 and math.dist(got_[3], world_(drive.RACK_17[0])) < 0.001
    dg_.s["arms"] = {}
    got_ = dg_.arms(1000, world_((17.2, -49.3, -4.4)))
    assert len(got_) in (6, 7) and math.dist(got_[-1], world_(drive.ROWS_17S[0][-1])) < 0.001 and any(
        math.dist(q, world_((16.7, -46.95, -4.0))) < 0.001 for q in got_), "from the stair's head round the corner"
    dg_.s.update({"arms": {}, "goal": drive.GOALS.index(40)})
    assert len(dg_.arms(1000, world_((24.3, -50.6, -4.0)))) in (9, 10)
    # one that has not seen the unit for 45 ticks is passed over (a wall in between), unless it is within
    # step_away; two bursts at most until then; one whose sight is not read is fought as before
    for away, seen, fights in ((3.5, 0, False), (3.5, -1, False), (3.5, 1, True), (3.5, None, True), (2.0, 0, True)):
        dh, senth, logh = fighter([(0, 60, 3, (away, 0.0, 0.25), seen)])
        dh.s["goal"] = drive.GOALS.index(45)
        for k in range(8):
            dh.s["hit_at"] = 1000 + 8 * k
            dh.fight(1.0, 1000 + 8 * k, here, ahead)
        assert dh.s["fight"]["on"] == fights, (away, seen, logh)
        assert ("none that sees the unit" in " ".join(logh)) != fights, logh
        assert (sum("trigger" in l for l in senth) <= 5) or seen not in (0, -1), senth
    # seen again it is fought again, and the nearer hidden one does not hide the farther one that sees it
    dh, senth, logh = fighter([(0, 60, 3, (3.0, 0.0, 0.25), 0), (1, 60, 3, (3.8, 0.0, 0.25), 2)])
    dh.s["blind"] = {0: 900}
    assert dh.fight(1.0, 1000, here, ahead) and dh.s["fight"]["target"] == 1, dh.s["fight"]
    dh.s["actors"] = [(0, 60, 3, (3.0, 0.0, 0.25), 1)]
    assert dh.fight(1.0, 1300, here, ahead) and dh.s["fight"]["target"] == 0 and dh.s["blind"] == {}
    # one within step_away that has not seen it for 150 ticks is passed over too, unless the unit was hit since
    dh.s["blind"] = {0: 1000}
    for now_, hit_, over_ in ((1149, 900, False), (1150, 900, True), (1150, 1001, False)):
        dh.s["hit_at"] = hit_
        assert dh.hidden((0, 60, 3, (1.6, 0.0, 0.25), 0), 1.6, now_) == over_, (now_, hit_)
    # (a sight noted in a later game time, the level set back since, begins again)
    dh.s["blind"] = {0: 5000}
    assert not dh.hidden((0, 60, 3, (3.0, 0.0, 0.25), 0), 3.0, 1300) and dh.s["blind"] == {0: 1300}
    # one whose body and shield four full bursts do not lower is left alone while it stays there; one they lower
    # is fought on; one within step_away is never left, nor one within 5.0 that hits the unit
    for away, falls, stays, hit_ in ((3.5, 0.0, False, False), (5.5, 0.0, False, True), (3.5, 0.0, True, True),
                                     (3.5, 0.05, True, True), (2.0, 0.0, True, True)):
        dz_, sentz, logz = fighter([(0, 60, 3, (away, 0.0, 0.25), 1, 2.0)], swap_bursts=0, charge=0, step_away=2.2)
        dz_.s["goal"] = drive.GOALS.index(45)
        for k in range(7):
            dz_.s["hit_at"] = 1000 + 16 * k if hit_ else 930
            dz_.s["actors"] = [(0, 60, 3, (away, 0.0, 0.25), 1, 2.0 - falls * k)]
            dz_.fight(1.0, 1000 + 16 * k, here, ahead)
        assert ("lost nothing to 4 full bursts" in " ".join(logz)) != stays, (away, falls, hit_, logz)
        assert (0 in dz_.s.get("spent", {})) != stays
        if falls:
            assert abs(dz_.s["fight"]["harm"] - 0.3) < 1e-6, dz_.s["fight"]
    # a finer push where one tick at half deflection would pass the target, and longer pushes at a fast pace
    dp_, sentp, logp_ = fighter([])
    dp_.look_state()["rate"]["x0.5"] = 9.0
    assert dp_.look_push("x", 5.0, 100, 0.0, 0.0) == ("+0 stick right -0.38 0", 1) and "xfine" in dp_.s["fight"]["rate"]
    assert dp_.look_push("x", 12.0, 100, 0.0, 0.0) == ("+0 stick right -0.50 0", 1)
    dp_.s["fight"]["rate"].update({"x0.5": 0.4, "xlong": 1.5})
    assert dp_.look_push("x", 20.0, 100, 0.0, 0.0)[1] == 8 and dp_.ticks_a_second() == 8.0
    dp_.s["pace"] = [(10.0 + k, 1000 + 30 * k) for k in range(6)]
    assert dp_.ticks_a_second() == 30.0
    assert dp_.look_push("x", 7.0, 100, 0.0, 0.0) == ("+0 stick right -0.50 0", 12)
    assert dp_.look_push("x", 20.0, 100, 0.0, 0.0) == ("+0 stick right -0.75 0", 9)
    # (a wide turn at that pace: full deflection over 70 degrees, its rate apart, let go as the view nears its end)
    assert dp_.look_push("x", 60.0, 100, 0.0, 0.0) == ("+0 stick right -0.75 0", 32)
    assert dp_.look_push("x", 120.0, 100, 0.0, 0.0) == ("+0 stick right -1.00 0", 32)
    assert dp_.look_judge(110, 60.0, 0.0) and not dp_.look_judge(120, 102.0, 0.0) and \
        abs(dp_.s["fight"]["rate"]["xfull"] - (1.5 + 0.5 * 102.0 / 20)) < 0.01, dp_.s["fight"]["rate"]
    # a look push over a stall of the game teaches nothing (8 ticks over 5 seconds turned the view 181
    # degrees), the pace after it is the last second's, and a rate already spoilt does not cut a turn short
    for gap_, learns_ in ((5.0, False), (0.25, True)):
        dp_, sentp, logp_ = fighter([])
        pace_ = [(10.0 + 0.25 * k, 1000 + 7 * k) for k in range(40)]
        dp_.look_state()["rate"].update({"x0.5": 0.7, "x0.75": 1.0, "xlong": 1.5})
        dp_.s["pace"] = list(pace_)
        line_, n_ = dp_.look_push("x", -64.0, pace_[-1][1], 0.0, 0.0)
        assert line_ == "+0 stick right 0.75 0" and n_ >= 20, (line_, n_)
        dp_.s["pace"].append((pace_[-1][0] + gap_, pace_[-1][1] + 9))
        assert not dp_.look_judge(pace_[-1][1] + 9, -70.0, 0.0), logp_
        assert (dp_.s["fight"]["rate"]["xlong"] != 1.5) == learns_, (gap_, dp_.s["fight"]["rate"])
        if gap_ > 1.0:
            assert dp_.ticks_a_second() < 28.0
            dp_.s["pace"] += [(pace_[-1][0] + gap_ + 0.25 * k, pace_[-1][1] + 9 + 7 * k) for k in range(1, 6)]
            assert dp_.ticks_a_second() == 28.0
            dp_.s["fight"]["rate"]["xlong"] = 13.2
            assert dp_.look_push("x", 60.0, 9000, 0.0, 0.0)[1] == 19          # (0.8 of 60 at 2.5 a tick)
            # at that pace 46 degrees go in one long push, let go within 8 of its end; at 8 ticks a second in short ones
            dp_.s["fight"]["rate"].update({"x0.75": 1.3, "xlong": 1.5})
            assert dp_.look_push("x", 46.0, 9000, 0.0, 0.0) == ("+0 stick right -0.75 0", 25)
            assert dp_.look_judge(9020, 30.0, 0.0) and not dp_.look_judge(9024, 39.0, 0.0), logp_
            dp_.s["pace"] = []
            assert dp_.look_push("x", 46.0, 9100, 0.0, 0.0)[1] == 8
    # a retreat with an enemy at the unit's side: the fight with it begins within 1.5 and, once on, goes on until
    # none is within step_away, 2.2
    for away, on, fights in ((1.4, False, True), (2.1, False, False), (2.1, True, True), (2.6, True, False)):
        dc_, sentc_, logc_ = fighter([(0, 62, 3, (away, 0.0, 0.25), 1)], hints=0)
        dc_.actors, dc_.shield, calls = (lambda *a: None), (lambda *a: True), []
        dc_.fight = lambda *a, **k: calls.append(a) or True
        dc_.s.update({"goal": drive.GOALS.index(16), "retreat": 900, "hit_at": 990, "play": 1.0, "fa_settled": True,
                      "max_tick": 1000, "fight": {"on": on, "since": 950, "bursts": 0, "pushes": 0, "rate": {}},
                      "vit_now": (1.0, 1.0, 1.0, 0.1),
                      "passed": [(46, 10)]})
        dc_.play(50.0, 1000, {}, None, here, ahead)
        assert len(calls) == fights, (away, on, calls, logc_)
    # beside the goal's box the unit goes on in whatever its shield, but not from under the box
    for below, shielded in ((0.0, 0), (-3.0, 1)):
        dc_, sentc_, logc_ = fighter([], hints=0)
        dc_.actors, dc_.fight, calls = (lambda *a: None), (lambda *a, **k: False), []
        dc_.shield = lambda *a: calls.append(a) or True
        dc_.s.update({"goal": drive.GOALS.index(16), "play": 1.0, "fa_settled": True, "max_tick": 1000,
                      "vit_now": (1.0, 1.0, 1.0, 0.1), "passed": [(46, 10)]})
        dc_.play(50.0, 1000, {drive.box_spec(16, o): struct.pack("<3f", *v) for o, v in zip(drive.BOX_FIELDS, (
            (1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (here[0] + 1.0, here[1] - 1.0, here[2] - below), (1.0, 2.0, 2.0)))},
                 None, here, ahead)
        assert len(calls) == shielded, (below, calls, logc_)
    # the last stretch to volume 4 is run: from within 10 of it, no fight and no way back until the unit is
    # there, however low the shield gets, for 900 ticks; not from farther off, nor begun with less than 0.6 of the
    # shield, or from a retreat (as here) with less than all of it
    for off_, shield_, later_, ran_ in ((6.0, 0.96, 0, True), (6.0, 0.96, 300, True), (6.0, 0.96, 950, False),
                                        (12.0, 0.96, 0, False), (6.0, 0.9, 0, False)):
        du_, sentu_, logu_ = fighter([(1, 61, 3, (1.5, 0.0, 0.0), 3, 2.0)], hints=0)
        du_.actors, calls = (lambda *a: None), []
        du_.fight = lambda *a, **k: calls.append("fight") or True
        du_.s.update({"goal": drive.GOALS.index(4), "play": 1.0, "fa_settled": True, "max_tick": 1000,
                      "passed": [(35, 10)], "hit_at": 995, "retreat": 990})
        box4 = dict((drive.box_spec(4, o), struct.pack("<3f", *v)) for o, v in zip(drive.BOX_FIELDS, (
            (1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (here[0] + off_, here[1] - 1.0, here[2] - 0.5), (1.0, 2.0, 2.0))))
        box4[drive.VITALITY] = struct.pack("<4f", 30.0, 70.0, 1.0, shield_)
        du_.play(50.0, 1000, box4, None, here, ahead)
        if later_:
            box4[drive.VITALITY] = struct.pack("<4f", 30.0, 70.0, 0.5, 0.0)
            du_.s["hit_at"] = 995 + later_
            calls.clear()
            du_.play(60.0, 1000 + later_, box4, None, here, ahead)
        assert (not calls) == ran_ and ("a run for it" in " ".join(logu_)) == (off_ < 10.0 and shield_ > 0.95), (
            off_, shield_, later_, calls, logu_)
        assert not ran_ or "retreat" not in du_.s and any("stick left" in l for l in sentu_[-3:]), (sentu_, logu_)
    far4 = [((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (k_, 0.0, 0.0), (1.0, 1.0, 1.0)) for k_ in (12.0, 14.0)]
    du_.s.update(rush=1000, hint_i=3)
    du_.s.pop("retreat", None)
    assert du_.rush(1.0, 1100, (0.0, 0.0, 0.0), 4, far4[0]) and du_.rush(1.0, 1110, (0.0, 0.0, 0.0), 4, None)
    assert not du_.rush(1.0, 1120, (0.0, 0.0, 0.0), 4, far4[1]) and "the run is over after 120" in logu_[-1], logu_
    du_.run_for(1.0, 1200, (0.0, 0.0, 0.0), "near")
    assert du_.s["hint_i"] == 3
    du_.s["retreat"] = 1190
    du_.run_for(1.0, 1200, (0.0, 0.0, 0.0), "from a retreat")
    assert "hint_i" not in du_.s and "retreat" not in du_.s
    dp_.look_state()["rate"]["ytilt"] = 1.0
    assert dp_.look_push("y", -15.0, 100, 0.0, 0.0) == ("+0 stick right 0 -0.75", 12)
    assert dp_.look_push("y", -5.0, 100, 0.0, 0.0) == ("+0 stick right 0 -0.50", 8)
    # the second level's look tests answered as they come: the script's pushes in seconds dropped
    # before the first is made, a push up in script 61 and down in 62 while the start-up thread waits there, once
    # in 60 ticks, and the walk test's step and what follows it once the thread waits in script 69
    with open(os.path.join(HERE, "scripts", "tutorial.txt")) as f:
        looks_script = run.drive_cut(f.read())[0]
    look_line, after, look_second = drive.look_part(looks_script)
    assert look_second == 670.0
    menus_made = looks_script + "now mark\n+0 tap start-button\nnow mark\n+0 press a-button 4t\n"
    assert drive.look_part(menus_made) == (look_line, after, look_second), "the driver's own menu lines taken for the script's"
    assert looks_script.split("\n")[look_line - 1].split()[1:3] == ["stick", "right"] and after[0] == "+0 stick left 0 1"
    assert drive.look_part("30 press a-button 8\n") is None and all(l.startswith("+") for l in after), after

    def level2_at(made):
        sent, log = [], []
        d = drive.Driver(sent.extend, lambda: looks_script, log.append, ["+1t stick left 0 0"], drive.parse_opts([]))
        d.made_line = made
        d.level2(300.0, 100, {}, here, ahead, None)
        return d, sent, log

    def thread(*frames):
        return (0, [(0, 0, 76, 0, 0, [("script" if f[0] == "s" else "function", int(f[1:])) for f in frames])])
    d2, sent2, log2 = level2_at(look_line - 1)
    d2.level2(301.0, 110, {}, here, ahead, thread("f0", "s68", "f0"))
    assert sent2 == ["+0 drop"] and d2.s["l2"]["phase"] == "looks", sent2
    at_ = 500
    for k, (script, up) in enumerate(((61, 1), (62, -1), (61, 1), (62, -1))):
        test_ = thread("f6", "f21", "f0", "s%d" % script, "f0", "s68", "f0")
        d2.level2(310.0, at_, {}, here, ahead, test_)
        d2.level2(311.0, at_ + 59, {}, here, ahead, test_)          # (not again before 60 ticks)
        assert sent2[1 + 2 * k:] == ["+0 stick right 0 %d" % up, "+%dt stick right 0 0" % (12 if k else 8)], sent2
        d2.level2(312.0, at_ + 70, {}, here, ahead, thread("f0", "s68", "f0"))      # (between the tests: no push)
        at_ += 100
    d2.level2(313.0, at_, {}, here, ahead, thread("f0", "s69", "f0"))
    assert len(sent2) == 9
    d2.level2(314.0, at_ + 9, {}, here, (0.0, 1.0, 0.0), thread("f0", "f21", "f0", "s69", "f0"))
    assert abs(d2.s["fa"] - math.pi / 2) < 1e-6, "the start's frame not taken anew after the look tests"
    assert sent2[9:] == after and d2.s["l2"]["phase"] == "wait" and d2.s["l2"]["ticks"] == 177, d2.s["l2"]
    d2.level2(315.0, at_ + 20, {}, (0.6, 0.0, 0.0), ahead, None)
    assert d2.s["l2"]["moved_at"] == at_ + 20 and len(sent2) == 9 + len(after)
    # with the menus by their screens the driver's own lines, after these in the file, were made long before: the push's second
    # tells whether it is still to come
    for sec_, dropped in ((400.0, True), (669.0, False), (700.0, False)):
        d2, sent2, log2 = level2_at(look_line + 40)
        d2.o["menus"] = "new:easy"
        d2.level2(sec_, 110, {}, here, ahead, thread("f0", "s68", "f0"))
        assert (sent2 == ["+0 drop"]) == dropped and bool(sent2) == dropped, (sec_, sent2)
    # the first level's scene and the third's opening scene are skipped by the A button, every 150 ticks, only with the menus by
    # their screens and never once the third level's play has begun
    for menus_, count_, more, presses in (("new:easy", 0, {"menus_done": True}, 2), ("new:easy", 0, {}, 0), ("", 0, {"menus_done": True}, 0),
                                          ("new:easy", 52, {"menus_done": True, "lvl": 300.0}, 2), ("new:easy", 7, {"menus_done": True}, 0),
                                          ("new:easy", 52, {"menus_done": True, "lvl": 300.0, "play": 310.0}, 0),
                                          ("new:easy", 52, {"menus_done": True, "lvl": 339.5}, 1)):
        sent2 = []
        d2 = drive.Driver(sent2.extend, lambda: looks_script, lambda text: None, [], drive.parse_opts([]))
        d2.o["menus"] = menus_
        d2.s.update(more)
        for sec_, tick_ in ((330.0, 30), (340.0, 70), (341.0, 100), (344.0, 200), (345.0, 230)):
            d2.first_scenes(sec_, tick_, count_, here)
        assert sent2 == ["+0 press a-button 4t"] * presses, (menus_, count_, more, sent2)
    # a test that goes on is answered again; a script whose look pushes have begun, or a thread not read, is left
    # to its own pushes
    d2, sent2, log2 = level2_at(look_line - 1)
    for t_ in (500, 560):
        d2.level2(310.0, t_, {}, here, ahead, thread("f6", "f21", "f0", "s61", "f0"))
    assert sent2.count("+0 stick right 0 1") == 2, sent2
    for made, threads_ in ((look_line, thread("f0", "s68", "f0")), (look_line - 1, None), (None, thread("f0", "s68"))):
        d2, sent2, log2 = level2_at(made)
        d2.level2(301.0, 110, {}, here, ahead, threads_)
        assert not sent2 and d2.s["l2"]["phase"] == "wait", (made, sent2)
    # the target is the nearest enemy that sees the unit, whatever stands nearer and does not; one
    # within step_away comes first all the same; and a target that has not seen it for 40 ticks is left for one that
    # does
    for foes_, aim_ in (([(0, 60, 3, (0.0, 3.0, 0.0), 0, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)], 1),
                         ([(0, 60, 3, (0.0, 3.0, 0.0), 2, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)], 0),
                         ([(0, 60, 3, (0.0, 1.5, 0.0), 0, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)], 0),
                         ([(0, 60, 3, (0.0, 3.0, 0.0), 0, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 0, 2.0)], 0)):
        dt_, sentt, logt = fighter(foes_)
        dt_.s["hit_at"] = 1000
        assert dt_.fight(1.0, 1000, here, ahead) and dt_.s["fight"]["target"] == aim_, (foes_, dt_.s["fight"])
    dt_, sentt, logt = fighter([(0, 60, 3, (0.0, 3.0, 0.0), 2, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)])
    dt_.s["hit_at"] = 1000
    assert dt_.fight(1.0, 1000, here, ahead) and dt_.s["fight"]["target"] == 0
    dt_.s["actors"] = [(0, 60, 3, (0.0, 3.0, 0.0), 0, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)]
    assert dt_.fight(1.6, 1050, here, ahead) and dt_.s["fight"]["target"] == 1, dt_.s["fight"]
    # after the second set back to one save the view turns to where the one stood that hit the unit, then the walk
    # goes on; the first set back does not wait for it
    for n_, turns_ in ((1, False), (2, True)):
        logq, sentq = [], []
        dq = drive.Driver(sentq.extend, lambda: "", logq.append, [], drive.parse_opts([]))
        dq.s.update({"origin": (0.0, 0.0, 0.0), "fa": 0.0, "vit_now": (1.0, 1.0, 1.0, 1.0), "fw_now": ahead,
                     "hit_by": (0.0, 5.0, 0.0), "restored": {"tick": 5000, "n": n_}})
        assert (dq.restored(1.0, 5400, here) is None) == turns_, (n_, sentq)
        assert any("stick right -" in l for l in sentq) == turns_, sentq
        dq.s["fw_now"] = (0.0, 1.0, 0.0)
        assert dq.restored(1.0, 5500, here) is False and "restored" not in dq.s, dq.s
    # the waits from volume 34 on by their scripts' own frames; a script not read says nothing
    for goal_, th_, said in ((34, {369: "f6,f21,f0"}, True), (34, {369: "f33,f21,f0"}, False),
                             (35, {369: "f6,f21,f0"}, False), (35, {369: "f0,s368,f0"}, True),
                             (29, {373: "f33,f21,f0"}, False), (29, {373: "f18,f21,f0"}, True),
                             (21, {376: "f34,f5,f21,f0"}, False), (21, {376: "f13,f21,f0"}, True),
                             (31, {376: "f33,f21,f0"}, False), (31, {376: "f16,f21,f0"}, True),
                             (31, {376: "f34,f5,f21,f0"}, True), (26, {376: "f34,f5,f21,f0"}, False),
                             ("last", {387: "f18,f21,f0,s380"}, False), ("last", {387: "f0,s380,f0"}, False),
                             ("last", {387: "f326,f18,f21,f0"}, False),
                             ("last", {387: "f0,s9,f0"}, True), ("last", {387: ""}, False), (4, {}, False)):
        dq.s["threads"] = th_
        assert bool(dq.told(goal_)) == said, (goal_, th_)
    dq.s["threads"] = {}
    assert not any(dq.told(g_) for g_ in drive.GOALS)
    # after the level's end the driver only watches: the next level's ticks, begun again, are no set back
    logz, sentz = [], []
    dz = drive.Driver(sentz.extend, lambda: "", logz.append, [], drive.parse_opts([]))
    dz.s.update({"play": 1.0, "lvl": 0.5, "goal": drive.GOALS.index("end"), "passed": [("last", 9000)],
                 "max_tick": 9000})
    for sec_, tick_, count_ in ((10.0, 9100, 52), (11.0, 9200, 52), (12.0, 30, 52), (13.0, 60, 47), (14.0, 90, 47)):
        dz.sample(sec_, tick_, {drive.VOLUMES: count_})
    assert not sentz and drive.GOALS[dz.s["goal"]] == "end" and not any("set back" in l for l in logz), logz
    assert len([l for l in logz if "after the level's end" in l]) == 2, logz
    # (but for its closing scene, which the A button skips: pressed from 300 ticks on, every 150; not with skip=0)
    for opts_, presses_ in (([], 2), (["skip=0"], 0)):
        sentz = []
        dz = drive.Driver(sentz.extend, lambda: "", logz.append, [], drive.parse_opts(opts_))
        dz.s.update({"play": 1.0, "lvl": 0.5, "goal": drive.GOALS.index("end"), "passed": [("last", 9000)], "max_tick": 9000})
        for sec_, tick_, count_ in ((10.0, 9200, 52), (11.0, 9310, 52), (12.0, 9400, 52), (13.0, 9470, 52), (14.0, 30, 132)):
            dz.sample(sec_, tick_, {drive.VOLUMES: count_})
        assert sentz == ["+0 press a-button 4t"] * presses_, (opts_, sentz)
    # the door before volume 21: the way walked as far as it, a wait there while it is shut, and none once it is open
    # or where it is not read
    dq.s.update({"goal": drive.GOALS.index(21), "passed": [(29, 1000)], "dev": {424: 0.0}, "hint_i": 3})
    assert "424 shut" in dq.hold(21, 1100) and dq.hold_walk(21, here)
    dq.s["hint_i"] = len(drive.HINTS[21]) - 1
    assert not dq.hold_walk(21, here)
    dq.s["dev"] = {424: 1.0}
    assert dq.hold(21, 1200) is None and dq.s["hold_open"] == 21
    dq.s.pop("hold_open")
    dq.s["dev"] = {}
    assert dq.hold(21, 1200) is None
    # meanwhile the walk at the nearest enemy within reach, on the same floor before one above; another once it is gone
    dq.s.update({"team": 1, "actors": [(4, 60, 3, (6.0, 0.0, 5.0), 1, 2.0), (5, 61, 3, (9.0, 0.0, 0.0), 1, 2.0),
                                       (6, 62, 1, (1.0, 0.0, 0.0), None, 2.0)], "moved_once": True})
    del sentq[:]
    assert not dq.hunt(1.0, 2000, here, ahead, 4.0) and not sentq
    dq.s["faced"] = 3
    assert dq.hunt(1.0, 2000, here, ahead, 20.0) and dq.s["hunted"]["who"] == 5, dq.s["hunted"]
    assert dq.s["pending"]["target"][:2] == (9.0, 0.0) and sentq[-2].startswith("+0 stick left"), sentq
    dq.s["actors"] = dq.s["actors"][:1]
    assert dq.hunt(1.0, 2050, here, ahead, 20.0) and dq.s["hunted"]["who"] == 4
    dq.s["actors"] = []
    assert not dq.hunt(1.0, 2060, here, ahead, 20.0) and "hunted" not in dq.s and "pending" not in dq.s
    # a jump's run-up is come to within 0.15 by short pushes, eight at most; any other place within 0.45
    run_up = [(0.0, 0.0, 0.0), (0.0, 3.0, 0.0), (1.5, 3.0, 1.0, "jump"), (3.0, 3.0, 1.3)]
    assert [drive.Driver.arrived(run_up, {"hint_i": i_}) for i_ in range(4)] == [0.45, 0.15, 0.45, 0.45]
    assert drive.Driver.arrived(run_up, {"hint_i": 1, "aims": 8}) == 0.45
    logj, sentj = [], []
    dj_ = drive.Driver(sentj.extend, lambda: "", logj.append, [], drive.parse_opts([]))
    dj_.s.update({"goal": drive.GOALS.index(9), "moved_once": True, "origin": (0.0, 0.0, 0.0), "fa": 0.0})
    dj_.hints = {9: run_up}
    far_box = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (20.0, 20.0, 0.0), (1.0, 1.0, 1.0))
    dj_.s.update({"hint_i": 1, "hint_fail": 0})
    at_y, ticks_ = 2.7, 1000
    for k in range(3):
        dj_.approach(9, far_box, (0.0, at_y, 0.0), ahead, ticks_, 1.0)
        assert dj_.s["hint_i"] == 1 and dj_.s["pending"].get("aim") and dj_.s["pending"]["n"] <= 4, dj_.s["pending"]
        ticks_ += dj_.s["pending"]["n"] + 10
        at_y += 0.02                                    # (hardly moved: such a push counts as no failure)
    assert dj_.s["hint_fail"] == 0 and not any("press a-button" in l for l in sentj), (dj_.s, sentj)
    dj_.approach(9, far_box, (0.0, 2.9, 0.0), ahead, ticks_, 1.0)
    assert dj_.s["hint_i"] == 2 and "+3t press a-button 4t" in sentj, sentj[-5:]
    # a jump that has begun is let end, whatever comes near meanwhile; then the fight
    for at_tick, fights_ in ((1010, False), (1036, False), (1051, True)):
        dw_, sentw, logw = fighter([])
        row = drive.actor_specs(0)
        dw_.s.update({"goal": drive.GOALS.index(39), "passed": [(40, 500)], "play": 1.0, "fa_settled": True,
                      "max_tick": 1000,
                      "goals15": True, "was_passive": False,
                      "pending": {"t0": 1000, "n": 30, "from": here, "target": (0.0, 2.0), "why": "hint", "up": True}})
        dw_.play(9.0, at_tick,
                 {drive.TEAM: 1, row[0]: 1, row[2]: 60, row[3]: struct.pack("<3f", 3.0, 0.0, 0.0), row[4]: 3},
                 None, here, ahead)
        assert bool(sentw) == fights_ and bool(dw_.s["fight"].get("on") if dw_.s.get("fight") else False) == fights_, (
            at_tick, sentw, logw)
    # a slow view: its direction and the threads' times to the log, the same again 20 seconds later, then the push
    logv, sentv = [], []
    dv_ = drive.Driver(sentv.extend, lambda: "", logv.append, [], drive.parse_opts([]))
    dv_.pid = os.getpid()
    if dv_.thread_times():
        for k in range(12):
            dv_.pace(100.0 + 5.0 * k, 1000 + k, (1.0, 2.0, 3.0), (0.0, 1.0, 0.0))
            assert bool(sentv) == (k >= 8), (k, logv, sentv)
        assert "a slow view" in logv[0] and "facing 90.0 degrees round" in logv[0] and "waited" in logv[1] and \
            "turned away" in logv[2], logv
    # the other weapon after swap_bursts bursts at one target; a new target begins its own count
    dn, sentn, logn = fighter([(0, 60, 3, (3.0, 0.0, 0.25))], swap_bursts=3)
    for k in range(3):
        assert dn.fight(1.0 + k, 1000 + 16 * k, here, ahead)
    assert [l for l in sentn if "press" in l] == ["+0 press right-trigger 15t"] * 2 + ["+0 press y-button 4t"], sentn
    # (not one with rounds for one that reads none)
    for left_, swaps_ in (((180, 0), 0), ((180, 30), 1), ((0, 0), 1)):
        dx_, sentx, logx = fighter([(0, 60, 3, (3.0, 0.0, 0.25))], swap_bursts=3, charge=0)
        dx_.s["rounds"] = left_
        for k in range(3):
            assert dx_.fight(1.0 + k, 1000 + 16 * k, here, ahead)
        assert sum("y-button" in l for l in sentx) == swaps_, (left_, sentx)
    dn.s["fight"]["at_it"], dn.s["actors"] = 2, [(4, 60, 3, (3.0, 0.0, 0.25))]
    assert dn.fight(5.0, 1060, here, ahead) and sentn[-1] == "+0 press right-trigger 15t", sentn[-2:]
    # samples closer than a burst's 15 ticks count for the ticks between them only
    for k in (1063, 1066):
        assert dn.fight(5.0, k, here, ahead) and sentn[-1] == "+0 press right-trigger 15t", sentn[-2:]
    assert abs(dn.s["fight"]["at_it"] - 1.4) < 0.001, dn.s["fight"]
    # nearer or farther by the goal: an enemy 5 away begins a fight on the way to volume 43 only
    dg, sentg, logg = fighter([(0, 60, 3, (5.0, 0.0, 0.25))])
    assert not dg.fight(1.0, 1000, here, ahead)
    dg.s["goal"] = drive.GOALS.index(43)
    # (not while script 346's squads cannot die, before the doors past volume 42 open: only one at its side;
    # another squad's is fought there)
    dg.s["actors"] = [(0, 62, 3, (5.0, 0.0, 0.25))]
    assert not dg.fight(1.1, 1010, here, ahead)
    dg.s["dev"] = {445: 0.1, 446: 0.3}
    assert dg.fight(1.1, 1010, here, ahead)
    dg, sentg, logg = fighter([(0, 60, 3, (5.0, 0.0, 0.25))])
    dg.s["goal"] = drive.GOALS.index(43)
    assert dg.fight(1.1, 1010, here, ahead)
    # at the head of the stair before volume 17 the unit stands while one of script 346's is by the doorway
    for foe_, squad_, at_, holds_ in (((18.75, -45.7, -4.0), 62, (16.0, -47.7, -4.0), True),
                                      ((18.75, -45.7, -4.0), 63, (16.0, -47.7, -4.0), False),
                                      ((18.75, -45.7, -4.0), 62, (18.7, -47.1, -5.5), False)):
        dh_, senth_, logh_ = fighter([])
        dh_.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5), "goal": drive.GOALS.index(17)})
        place_, unit_ = (dh_.unframe(q) + (q[2] + 7.01,) for q in (foe_, at_))
        dh_.s["actors"] = [(0, squad_, 3, place_, 3, 2.0)]
        assert dh_.head_of_stair(1000, unit_, ahead) == holds_, (foe_, squad_, at_, logh_)
        assert not holds_ or dh_.head_of_stair(1290, unit_, ahead) and not dh_.head_of_stair(1320, unit_, ahead)
    # at that floor's doorway, before volume 41, one that does not see the unit is fired at from as far as 7.3;
    # not farther off or in, nor before another goal
    for goal_, at_, off_, fights_ in ((41, (19.8, -45.1, -4.0), 6.0, True), (41, (19.8, -45.1, -4.0), 7.2, False),
                                      (41, (23.5, -46.7, -4.0), 6.0, False), (40, (19.8, -45.1, -4.0), 6.0, False)):
        dm_, sentm_, logm_ = fighter([])
        dm_.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5), "goal": drive.GOALS.index(goal_)})
        unit_ = dm_.unframe(at_) + (3.01,)
        dm_.s["actors"] = [(0, 63, 3, dm_.unframe((at_[0] + off_, at_[1] - 3.0)) + (3.01,), 0, 1.0)]
        assert bool(dm_.fight(1.0, 1000, unit_, ahead)) == fights_, (goal_, at_, off_, logm_)
    # a cover place an enemy stands at is none
    dh_.s["actors"] = [(0, 62, 3, dh_.unframe((17.0, -43.3)) + (3.01,), 3, 2.0)]
    unit_ = dh_.unframe((18.5, -45.6)) + (3.01,)
    assert dh_.cover(unit_) is None
    dh_.s["actors"] = []
    assert dh_.cover(unit_) is not None
    # low on shield with the way back leading to the only enemy near: no way back, the fight goes on
    for foe_, back_ in (((-4.0, 0.0, 0.25), False), ((4.0, 0.0, 0.25), True)):
        db_, sentb_, logb_ = fighter([(0, 60, 3, foe_, 3)])
        db_.s.update({"goal": drive.GOALS.index(40), "vit_now": (30.0, 70.0, 1.0, 0.4), "hit_at": 1000,
                      "trail": [(-5.0, 0.0, 0.0), (-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)], "trail_full": [True] * 3, "dev": {}})
        assert db_.shield(1.0, 1000, here, ahead) == back_ and ("retreat" in db_.s) == back_, logb_
    # at a retreat's end still under fire from squads that cannot die: on after 60 ticks, with no retreat for 500; not
    # when no longer hit, nor before another goal
    for goal_, hit_, on_ in ((17, 1060, True), (17, 900, False), (40, 1060, False)):
        dr_, sentr_, logr_ = fighter([(0, 60, 3, (4.2, 0.0, 0.0), 3)])
        dr_.s.update({"goal": drive.GOALS.index(goal_), "vit_now": (30.0, 70.0, 0.9, 0.0), "retreat": 950,
                      "hit_at": hit_,
                      "retreat_path": [], "trail": [here], "trail_full": [True], "dev": {}})
        assert dr_.shield(1.0, 1000, here, ahead) and dr_.shield(1.1, 1040, here, ahead)
        assert dr_.shield(1.2, 1061, here, ahead) != on_ and (
            "those that cannot die: on" in " ".join(logr_)) == on_, logr_
        if on_:
            assert not dr_.shield(1.3, 1200, here, ahead) and "retreat" not in dr_.s
            dr_.s["trail"], dr_.s["trail_full"] = [(3.0, 0.0, 0.0)], [True]
            assert dr_.shield(1.4, 1600, here, ahead) and dr_.s["retreat"] == 1600, "a retreat again later"
    # before volumes 34 and 35 a fight's step back goes only where the unit has walked: straight back, else to a side of
    # it, else none; before any other goal straight back whatever the trail
    for goal_, trail_, line_ in ((35, (-0.6, 0.0), "-1.000"), (35, (0.0, 0.6), "0.000"), (35, (3.0, 0.0), "0"),
                                 (40, (3.0, 0.0), "-1.000")):
        de_, sente_, loge_ = fighter([])
        de_.s.update({"goal": drive.GOALS.index(goal_), "trail": [trail_ + (0.0,)]})
        got_ = de_.step_back({}, (1.0, 0.0, 0.0), (0.0, 0.0, 0.0), 0.0, 1000).split()
        assert got_[:2] == ["stick", "left"] and abs(float(got_[3]) - float(line_)) < 0.001, (goal_, trail_, got_)
        assert (got_[2:] == ["0", "0"]) == (line_ == "0") and de_.footing((0.0, 0.0, 0.0), 0.0) == (goal_ == 40), got_
    # nor does it stand where a retreat ended with its body falling and its bursts doing no harm: a run along the way,
    # of 400 ticks; it stands on with the body whole, no longer hit, or while the bursts do harm
    for body_, hit_, harm_, on_ in ((0.7, 1060, 0, True), (0.9, 1060, 0, False), (0.7, 990, 0, False),
                                    (0.7, 1060, 1040, False)):
        dr_, sentr_, logr_ = fighter([(0, 60, 3, (4.2, 0.0, 0.0), 3)])
        dr_.s.update({"goal": drive.GOALS.index(35), "vit_now": (30.0, 70.0, 0.9, 0.0), "retreat": 950, "hit_at": 1000,
                      "retreat_path": [], "trail": [here], "trail_full": [True], "dev": {},
                      "fight": {"harm_at": harm_}})
        assert dr_.shield(1.0, 1000, here, ahead)
        dr_.s.update({"vit_now": (30.0, 70.0, body_, 0.0), "hit_at": hit_})
        assert dr_.shield(1.2, 1061, here, ahead) != on_ and ("a run for it" in " ".join(logr_)) == on_, (body_, logr_)
        assert dr_.rush(1.3, 1400, here, 35, None) == on_ and not dr_.rush(1.4, 1470, here, 35, None), dr_.s
    # a fight is not broken off by time while it takes of its target
    for harm_, on_ in ((-10000, False), (1500, True)):
        df_, sentf_, logf_ = fighter([(1, 60, 3, (4.0, 0.0, 0.25), 3, 1.0)])
        df_.s["hit_at"] = 990
        assert df_.fight(1.0, 1000, here, ahead)
        most_ = df_.o["fight_max"]
        df_.s["hit_at"] = 1000 + most_
        df_.s["fight"]["harm_at"] = harm_ if harm_ < 0 else 1000 + most_ - 20
        df_.fight(2.0, 1010 + most_, here, ahead)
        assert df_.s["fight"]["on"] == on_, (harm_, logf_)
    # one 5.0 over the unit begins a fight before volume 21, whose group flies, and before no other
    for goal_, begun_ in ((21, True), (35, False)):
        df_, sentf_, logf_ = fighter([(1, 89, 3, (3.0, 0.0, 5.0), 3, 1.0)])
        df_.s.update({"goal": drive.GOALS.index(goal_), "hit_at": 990})
        assert df_.fight(1.0, 1000, here, ahead) == begun_, (goal_, logf_)
    # up to one that stands after its full bursts, not with rounds left and three that see the unit
    for others_, left_, goes_ in ((0, (90, 30), True), (1, (90, 30), True), (2, (90, 30), False), (2, (0, 0), True)):
        dw_, sentw_, logw_ = fighter([(0, 60, 3, (4.0, 0.0, 0.25), 3, 2.0)] + [
            (1 + k, 61, 3, (6.0, 2.0 + k, 0.25), 3, 2.0) for k in range(others_)])
        dw_.s.update({"vit_now": (30.0, 70.0, 1.0, 0.9), "hit_at": 1000, "rounds": left_})
        assert dw_.fight(1.0, 1000, here, ahead)
        dw_.s["fight"]["worked"] = 50
        dw_.fight(1.1, 1016, here, ahead)
        assert ("up to it for a blow" in " ".join(logw_)) == goes_, (others_, left_, logw_)
    # and with both weapons dry after two bursts without harm, a grenade's harm or not; it is not left alone then
    dw_, sentw_, logw_ = fighter([(0, 60, 3, (4.0, 0.0, 0.25), 3, 2.0)])
    dw_.s.update({"vit_now": (30.0, 70.0, 1.0, 0.9), "hit_at": 1000, "rounds": (0, 0)})
    assert dw_.fight(1.0, 1000, here, ahead)
    logw_.clear()
    dw_.s["fight"].update(harm=0.8, dry=1, charges=0, step=None, worked=0)
    dw_.fight(1.1, 1001, here, ahead)
    assert dw_.s["fight"]["step"] is None and not logw_, logw_
    dw_.s["fight"]["dry"] = 5
    dw_.fight(1.1, 1030, here, ahead)
    assert dw_.s["fight"]["charges"] == 1 and "left alone" not in " ".join(logw_), (logw_, dw_.s["fight"], sentw_[-4:])
    # a fight's target is not changed for one sample in which it does not see the unit, and a new one is kept 60 ticks
    dk_, sentk, logk = fighter([])
    two_ = lambda sight_: [(4, 65, 3, (2.7, 1.0, 0.25), sight_), (8, 76, 3, (4.6, -1.0, 0.25), 3)]
    for tick_, sight_, target_ in ((1000, 1, 4), (1010, 0, 4), (1020, 1, 4), (1030, 0, 4), (1070, 0, 8), (1080, 1, 8),
                                   (1125, 1, 8), (1140, 1, 4)):
        dk_.s["actors"], dk_.s["hit_at"] = two_(sight_), tick_
        (dk_.s.get("fight") or {}).pop("push", None)
        assert dk_.fight(10.0, tick_, here, ahead) and dk_.s["fight"]["target"] == target_, (tick_, dk_.s["fight"])
    # the walk turns the view its own way from goal 46 on: by a long push, then goes; not before that goal,
    # nor when the view is near it; three look pushes at most
    dv, sentv, logv = fighter([])
    assert not dv.face((-5.0, 0.0), here, ahead, 100) and not sentv
    dv.s["goal"] = drive.GOALS.index(2)
    assert not dv.face((5.0, 3.0), here, ahead, 100) and not sentv
    assert dv.face((-5.0, 0.5), here, ahead, 100) and sentv[0] == "+0 stick right -0.75 0", sentv
    n = dv.s["fight"]["push"]["n"]
    assert dv.face((-5.0, 0.5), here, at(20), 101) and len(sentv) == 2       # (still turning)
    assert not dv.face((-5.0, 0.5), here, at(150), 102 + n) and dv.s["faced"] == 0
    for k in range(4):
        got_ = dv.face((-5.0, 0.5), here, ahead, 1000 + 100 * k)
        assert got_ == (k < 3), k
    assert dv.face((5.0, 0.0), here, at(0, 40), 2000) and sentv[-2] == "+0 stick right 0 -0.75", sentv[-2:]
    # (before a jump, close: to within 5 degrees, by up to six pushes; the same view is near enough for a walk)
    dv, sentv, logv = fighter([])
    dv.s["goal"] = drive.GOALS.index(39)
    assert not dv.face((5.0, 0.0), here, at(-9), 100) and not sentv
    for k in range(8):
        got_ = dv.face((5.0, 0.0), here, at(-9), 1000 + 100 * k, True)
        assert got_ == (k % 7 < 6), k
    dv, sentv, logv = fighter([])
    dv.s["goal"] = drive.GOALS.index(39)
    assert not dv.face((5.0, 0.0), here, at(4), 100, True) and not sentv
    # the volumes that kill: those with a number whose bit is clear, kept out of by a search on their
    # floor; one off, and a volume without a number, are not
    d7, sent7, log7 = fighter([])
    rk = {drive.KILL_BITS[0]: 0xffffffff & ~(1 << 3), drive.KILL_BITS[1]: 0xffffffff}
    for n_, corner, k_ in ((5, (3.0, -1.0, -1.0), 3), (6, (-5.0, -1.0, -1.0), 40), (7, (0.0, 4.0, -1.0), 0xffff)):
        for field, v in zip(drive.BOX_FIELDS, ((1, 0, 0), (0, 0, 1), corner, (2, 2, 3))):
            rk[drive.box_spec(n_, field)] = struct.pack("<3f", *v)
        rk[drive.kill_spec(n_)] = k_
    d7.kills(100, rk, here)
    assert [n_ for n_, _ in d7.s["kill"]] == [5] and "on now: 5" in log7[-1] and "6 (middle" in log7[-1], log7
    d7.kills(110, rk, here)
    assert len(log7) == 1
    got7 = d7.new_search(here)["avoid"]
    assert (4, 0) in got7 and (3, 1) in got7 and (0, 0) not in got7 and (-4, 0) not in got7 and (1, 5) not in got7, got7
    assert (4, 0) not in d7.new_search((0.0, 0.0, 6.0))["avoid"]
    rk[drive.KILL_BITS[0]] = 1 << 3
    d7.kills(120, rk, here)
    assert d7.s["kill"] == [] and "on now: none" in log7[-1]
    assert all(w in drive.WATCHES for w in (drive.kill_spec(51),) + drive.KILL_BITS)
    # a run from a kept save: the start's frame taken from two boxes wherever the level lies, the
    # goals before the option's counted as passed, and no walk before the ticks run on from the save's
    turn, shift = 0.7, (31.0, -12.0, 5.0)
    rs = {drive.VOLUMES: 52, drive.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)}
    for n_, (mx, my, mz) in drive.FRAME_BY:
        wx = shift[0] + mx * math.cos(turn) - my * math.sin(turn)
        wy = shift[1] + mx * math.sin(turn) + my * math.cos(turn)
        for field, v in zip(drive.BOX_FIELDS, ((1, 0, 0), (0, 0, 1), (wx - 1, wy - 1, shift[2] + mz - 1), (2, 2, 2))):
            rs[drive.box_spec(n_, field)] = struct.pack("<3f", *v)
    fr_o, fr_a = drive.start_frame(rs)
    assert math.dist(fr_o, shift) < 1e-4 and abs(fr_a - turn) < 1e-6, (fr_o, fr_a)
    assert drive.start_frame({}) is None
    d6, sent6, log6 = [], [], []
    d6 = drive.Driver(sent6.extend, lambda: "", log6.append, [], drive.parse_opts(["resume=2"]))
    for sec_, tick_, place_ in ((1.0, 0, None), (2.0, 5, None), (3.0, 18700, (31.0, -12.0, 5.0)),
                                (4.0, 18712, (31.0, -12.0, 5.0))):
        assert "play" not in d6.s
        reads_ = dict(rs) if place_ is None else dict(rs, **{drive.PLACE: struct.pack("<3f", *place_)})
        d6.sample(sec_, tick_, reads_)
    assert d6.s["play"] == 4.0 and drive.GOALS[d6.s["goal"]] == 2 and len(d6.s["passed"]) == d6.s["goal"], d6.s
    assert all(abs(v) < 1e-3 for v in d6.frame((31.0, -12.0, 5.0))) and "from a kept save, at goal 2" in log6[-1], log6
    assert not sent6
    # the sampler's call chains: the first thread's only, of each sample; asked again, no change
    asked = []

    class Code:
        def call_chain(self, sp, pc, data, read_mem):
            asked.append(sp)
            return [sp]
    sampler = type("Sampler", (), {"code": Code()})()
    assert drive.quick_chains(sampler) and not drive.quick_chains(sampler) and not drive.quick_chains(None)
    for k in range(2):
        def read_mem(addr, n):
            return None
        assert [sampler.code.call_chain(10 * k + i, 0, b"", read_mem) for i in range(3)] == [[10 * k], [], []]
    assert asked == [0, 10], asked
    # the sampling interval: the run's own in a fight and soon after a hit, a second otherwise
    dq = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
    dq.sampler = type("Sampler", (), {"every": 0.5})()
    for state, tick_, want in (({}, 100, 1.0), ({"fight": {"on": True}}, 200, 0.5), ({"fight": {}}, 300, 1.0),
                               ({"hit_at": 290}, 400, 0.5), ({"hit_at": 290}, 500, 1.0), ({}, None, 1.0)):
        dq.s.update(state)
        dq.sample_rate(tick_)
        assert dq.sampler.every == want, (state, tick_, dq.sampler.every)
    # (or 10 of the game's ticks at its pace, never under the run's own interval)
    for pace_, own_, want in ((30, 0.12, 1.0 / 3.0), (5, 0.12, 1.0), (60, 0.25, 0.25)):
        dq = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
        dq.sampler = type("Sampler", (), {"every": own_})()
        dq.s["pace"] = [(k_ * 0.5, int(k_ * 0.5 * pace_)) for k_ in range(10)]
        dq.sample_rate(500)
        assert abs(dq.sampler.every - want) < 0.02, (pace_, own_, dq.sampler.every)
    # (and in a fight 4 of its ticks at the least, 0.4 s at the most; its own interval while the pace is unread)
    for pace_, want in ((40, 0.12), (30, 4.0 / 30.0), (16, 0.25), (3, 0.4), (None, 0.12)):
        dq = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
        dq.sampler = type("Sampler", (), {"every": 0.12})()
        dq.s["fight"] = {"on": True}
        if pace_:
            dq.s["pace"] = [(k_ * 0.5, int(k_ * 0.5 * pace_)) for k_ in range(10)]
        dq.sample_rate(500)
        assert abs(dq.sampler.every - want) < 0.02, (pace_, dq.sampler.every)
    # a long stand with the view on the floor: down once, and level again before the walk or with a
    # hit; none within 300 ticks of a hit
    dv8, sentw, logw = fighter([])

    def pitched(deg):
        return (math.cos(math.radians(deg)), 0.0, math.sin(math.radians(deg)))
    dv8.rest(pitched(0), 1000)
    # (a turn of 40 degrees or more goes four fifths of the way)
    assert sentw == ["+0 stick right 0 -0.75", "+12t stick right 0 0"], sentw
    dv8.rest(pitched(-30), 1010)
    assert len(sentw) == 2
    dv8.rest(pitched(-70), 1017)
    assert len(sentw) == 2 and "tilted from 0 to -70 degrees (wanted -60) in 17 ticks and 1 pushes" in logw[-1], logw
    dv8.rest(pitched(-70), 1030)
    assert len(sentw) == 2 and dv8.s["rested"]
    # (the first push turned 5.8 degrees a tick; one that turns too far is put right by the next)
    assert not dv8.risen(pitched(-70), 1040) and sentw[2:] == ["+0 stick right 0 0.75", "+11t stick right 0 0"], sentw
    assert not dv8.risen(pitched(35), 1060) and sentw[4:] == ["+0 stick right 0 -0.75", "+5t stick right 0 0"], sentw
    assert dv8.risen(pitched(2), 1070) and dv8.risen(pitched(2), 1080) and len(sentw) == 6, sentw
    # the stick's up sign: turned over by a tilt that goes the other way or stays at the stop it is to leave, not
    # by two small readings of the fight's own pushes
    ds8, sents8, logs8 = fighter([])
    ds8.look_state()["sign"]["y"] = -1.0
    assert not ds8.risen(pitched(-85), 1000) and sents8 == ["+0 stick right 0 -0.75", "+17t stick right 0 0"], sents8
    assert not ds8.risen(pitched(-85), 1020) and ds8.look_state()["sign"]["y"] == 1.0
    assert sents8[2] == "+0 stick right 0 0.75" and ds8.risen(pitched(-5), 1040), sents8
    for k, up_ in ((0, 1.7), (1, -0.4)):
        ds8.look_push("y", (-19.7, 3.6)[k], 1100 + 20 * k, 0.0, 0.0)
        ds8.look_judge(1112 + 20 * k, 0.0, up_)
    assert ds8.look_state()["sign"]["y"] == 1.0, logs8[-2:]
    dv8.s["hit_at"] = 1100
    dv8.rest(pitched(0), 1200)
    assert len(sentw) == 6, sentw
    # and on the walk: down with no enemy within 12, level with one within 9, no walk while it turns
    dv9, sentq, logq = fighter([(40, 3, (11.0, 0.0, 0.0))])
    dv9.s["goal"], dv9.s["actors"], dv9.s["team"] = 0, [(40, 6, 3, (11.0, 0.0, 0.0))], 1
    assert not dv9.quiet(here, pitched(0), 1000) and not sentq
    dv9.s["actors"] = [(40, 6, 3, (13.0, 0.0, 0.0)), (41, 2, 2, (3.0, 0.0, 0.0))]
    assert dv9.quiet(here, pitched(0), 1010) and sentq[0] == "+0 stick right 0 -0.75", sentq
    assert not dv9.quiet(here, pitched(-70), 1030) and len(sentq) == 2
    dv9.s["actors"] = [(40, 6, 3, (8.0, 0.0, 0.0))]
    assert dv9.quiet(here, pitched(-70), 1040) and sentq[2] == "+0 stick right 0 0.75", sentq
    assert not dv9.quiet(here, pitched(3), 1060) and "rested" not in dv9.s
    dv9.s["goal"] = drive.GOALS.index(46)
    dv9.s["actors"] = []
    assert not dv9.quiet(here, pitched(3), 1300) and len(sentq) == 4, sentq
    # the state saved before a goal and gone on from: the pause's presses 60 ticks after the way is
    # open, the menus' once the level is gone, no walk until the save's ticks run on, and once a run
    sv, slog = [], []
    d8 = drive.Driver(sv.extend, lambda: "", slog.append, [], drive.parse_opts(["save_at=2", "resume=2"]))
    r8 = dict(rs, **{drive.PLACE: struct.pack("<3f", 31.0, -12.0, 5.0)})
    for sec_, tick_ in ((1.0, 18700), (2.0, 18712), (3.0, 18724)):
        d8.sample(sec_, tick_, r8)
    assert not any("start-button" in l for l in sv), sv
    del sv[:]
    d8.sample(5.0, 18790, r8)
    assert sv == ["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"] + list(drive.QUIT_LINES), sv
    assert all("t " not in l.split(" ", 1)[0] + " " for l in sv), "the pause's presses are timed in seconds"
    del sv[:]
    for k in range(4):
        d8.sample(20.0 + k, 18790, r8)              # the pause: the level is there, no ticks
    assert not sv and d8.s["saving"]["phase"] == "quit"
    for k in range(5):
        d8.sample(40.0 + k, None, {drive.VOLUMES: None})
    assert sv == list(drive.AGAIN_LINES) and "lvl" in d8.s and "play" in d8.s, (sv, slog)
    del sv[:]
    for sec_, tick_ in ((90.0, 0), (91.0, 4), (92.0, 18700)):
        d8.sample(sec_, tick_, r8)
        assert d8.s["saving"]["phase"] == "load" and not sv, (sec_, sv, d8.s["saving"])
    d8.sample(93.0, 18711, r8)
    assert "saving" not in d8.s and any("the save goes on (tick 18711, left at 18790)" in t_ for t_ in slog), slog
    assert drive.GOALS[d8.s["goal"]] == 2 and len(d8.s["passed"]) == d8.s["goal"], d8.s
    for k in range(20):
        d8.sample(95.0 + k, 18720 + 12 * k, r8)
    assert not any("start-button" in l for l in sv), sv
    # no save with the game's last checkpoint long ago: it waits for one, at the next goals too
    sv2, slog2 = [], []
    d8b = drive.Driver(sv2.extend, lambda: "", slog2.append, [], drive.parse_opts(["save_at=2", "resume=2"]))
    old8 = dict(r8, **{drive.CHECKPOINT: 11000})
    for sec_, tick_ in ((1.0, 18700), (2.0, 18712), (3.0, 18724), (5.0, 18790), (6.0, 18802)):
        d8b.sample(sec_, tick_, old8)
    assert not any("start-button" in l for l in sv2), sv2
    assert sum("no save before goal 2 yet: the game's last checkpoint is of tick 11000" in t_ for t_ in slog2) == 1, slog2
    d8b.sample(7.0, 18814, dict(r8, **{drive.CHECKPOINT: 18806}))
    assert sv2[-1] == drive.QUIT_LINES[-1] and d8b.s["saving"]["phase"] == "quit", sv2
    assert any("the game's checkpoint is of tick 18806" in t_ for t_ in slog2), slog2
    # a file named save-now in the run's folder asks for a save of the next checkpoint (or, with "at once" in it, of the last one,
    # however old), and is taken away
    d8.folder = work
    open(os.path.join(work, "save-now"), "w").close()
    was8 = len(sv)
    d8.sample(119.0, 18990, dict(r8, **{drive.CHECKPOINT: 18990 - drive.SAVE_AGE - 40}))
    assert not any("start-button" in l for l in sv[was8:]) and os.path.exists(os.path.join(work, "save-now")), sv[was8:]
    with open(os.path.join(work, "save-now"), "w") as f:
        f.write("at once\n")
    d8.sample(120.0, 19000, dict(r8, **{drive.CHECKPOINT: 18990 - drive.SAVE_AGE - 40}))
    assert sv[-1] == drive.QUIT_LINES[-1] and d8.s["saving"]["phase"] == "quit", sv
    assert not os.path.exists(os.path.join(work, "save-now"))
    # a pause that did not open: closed and the walk taken up after 90 seconds
    del sv[:]
    d8.s["saving"] = {"phase": "quit", "at": 200.0, "out": 0, "tries": 1}
    d8.sample(291.0, 19000, r8)
    assert "saving" not in d8.s and "+0 tap b-button" in sv, sv
    # a search's blocked step made once more with a jump from goal 43 on, then its edge shut; before that goal
    # shut at once
    for g_, jumps in ((43, 1), (16, 0)):
        d5, sent5, log5 = fighter([], face=-1, hints=0)
        d5.s.update({"goal": drive.GOALS.index(g_), "straight_fail": 2, "moved_once": True})
        for k in range(3):
            d5.approach(g_, far_box, here, ahead, 1000 + 100 * k, 1.0 * k)
        assert sum("press a-button 4t" in l for l in sent5) == jumps, (g_, sent5)
        assert d5.s["search"]["failed"] == 2 - jumps, (g_, log5)
        if jumps:
            k = [i for i, l in enumerate(sent5) if "a-button" in l][0]
            assert sent5[k - 1].startswith("+0 stick left") and sent5[k] == "+3t press a-button 4t", sent5
            assert sent5[k + 1].endswith("t stick left 0 0") and any("again with a jump" in l for l in log5)
    # a known way's push that moved nothing is made again with a jump, before any goal
    dj, sentj, logj = fighter([], face=-1)
    dj.s.update({"goal": drive.GOALS.index(9), "moved_once": True})
    for k, x in enumerate((0.0, 1.0, 1.0)):
        dj.approach(9, far_box, (x, 0.0, 0.0), ahead, 1000 + 100 * k, 1.0 * k, hints={9: [(9.0, 0.0), (12.0, 0.0)]})
        assert sum("press a-button 4t" in l for l in sentj) == (k == 2), (k, sentj)
    # a tilt that three quarters would take over 20 ticks for goes at full deflection, its rate apart
    dq_, sentq_, logq_ = fighter([])
    dq_.look_state()["rate"]["ytilt"] = 0.5
    assert dq_.tilt(0.0, at(0, -60), 1000) and sentq_ == ["+0 stick right 0 1.00", "+32t stick right 0 0"], sentq_
    assert not dq_.tilt(0.0, at(0, -4), 1040) and dq_.look_state()["rate"]["ytilt"] == 0.5, logq_
    assert abs(dq_.look_state()["rate"]["yfull"] - (0.75 + 0.5 * 56.0 / 32)) < 0.01, dq_.look_state()["rate"]
    # volume 17 counts as passed once script 349 has cleared global 24, wherever the unit is by then
    for g24, goal_ in ((1, 17), (0, 41), (None, 17)):
        ds_, sents_, logs_ = fighter([], hints=0)
        ds_.actors, ds_.extras = (lambda *a: None), (lambda *a: None)
        ds_.s.update({"goal": drive.GOALS.index(17), "g24": g24, "play": 1.0, "fa_settled": True, "max_tick": 1000,
                      "vit_now": (1.0, 1.0, 1.0, 1.0), "passed": [(42, 900)]})
        ds_.play(50.0, 1000, {}, None, here, ahead)
        assert drive.GOALS[ds_.s["goal"]] == goal_, (g24, ds_.s["goal"], logs_)
    # and volume 41 once that script stands at its wait for volume 40, not at the wait for volume 41 itself
    for state_, goal_ in (("f33,f21,f0", 41), ("f6,f21,f0", 40), ("f28,f33,f21,f0", 41)):
        ds_, sents_, logs_ = fighter([], hints=0)
        ds_.actors, ds_.extras = (lambda *a: None), (lambda *a: None)
        ds_.s.update({"goal": drive.GOALS.index(41), "threads": {349: state_}, "play": 1.0, "fa_settled": True,
                      "max_tick": 1000, "vit_now": (1.0, 1.0, 1.0, 1.0), "passed": [(17, 900)]})
        ds_.play(50.0, 1000, {}, None, here, ahead)
        assert drive.GOALS[ds_.s["goal"]] == goal_, (state_, ds_.s["goal"], logs_)
    # a retreat goes to the latest place of the trail that is farther from the enemies, not merely back
    for foe_, back_to in (((-6.0, 0.0, 0.0), (5.0, 0.0, 0.0)), (None, (-5.0, 0.0, 0.0))):
        de_, sente_, loge_ = fighter([(0, 62, 3, foe_, 1)] if foe_ else [])
        de_.s.update({"vit_now": (1.0, 1.0, 1.0, 0.1), "goal": drive.GOALS.index(16),
                      "trail": [(5.0, 0.0, 0.0), (0.0, 1.0, 0.0), (-5.0, 0.0, 0.0), (-1.0, 0.0, 0.0)],
                      "trail_full": [True] * 4})
        assert de_.shield(1.0, 1000, here, ahead) and de_.s["retreat_path"][-1] == back_to, (foe_, de_.s["retreat_path"])
    # on volume 17's floor, set back into the open with no trail behind it: to the nearest place known to
    # be out of the enemies' sight, whatever the trail, and from there forward again to where the shield fell
    # (in the world's places, as the driver's own are: this level's start frame is turned by -57.5 degrees)
    def in_world(d_, q):
        return d_.unframe(q) + (q[2] + d_.s["origin"][2],)

    def framed(d_):
        d_.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5)})
        return d_
    for goal_, at_, to_, n_ in ((41, (20.8, -45.2, -4.0), 0, 2), (17, (23.4, -46.7, -4.0), 1, 4),
                                (17, (23.4, -48.0, -4.0), 2, 2), (41, (21.4, -44.5, -4.0), 1, 4),
                                (41, (23.25, -50.0, -4.0), 3, 1), (41, (18.2, -44.5, -4.0), 0, 1),
                                (41, (20.3, -52.5, -4.0), 4, 2),
                                (41, (19.75, -45.49, -5.4), None, 0), (40, (19.75, -45.49, -4.0), None, 0),
                                (41, (26.4, -55.8, -4.0), None, 0)):
        dc_ = framed(fighter([])[0])
        dc_.s["goal"] = drive.GOALS.index(goal_)
        got_ = dc_.cover(in_world(dc_, at_))
        assert (got_ is None) == (to_ is None) and len(got_ or ()) == n_, (goal_, at_, got_)
        assert got_ is None or math.dist(dc_.frame(got_[-1]), drive.COVER_17[to_][0][-1]) < 0.001, (goal_, at_, got_)
    # (volume 39's platform: down its stair; not from under it)
    for goal_, at_, n_ in ((18, (31.1, -63.5, -2.0), 3), (39, (29.0, -63.0, -2.1), 4), (39, (31.0, -63.5, -4.0), 0),
                           (18, (25.0, -62.0, -2.5), 0), (21, (7.5, -76.2, -8.0), 2), (21, (12.0, -81.2, -4.0), 1),
                           ("last", (-38.4, -48.6, -27.0), 3), ("last", (-40.7, -52.7, -27.0), 2),
                           (31, (-7.6, -66.9, -13.0), 2), (31, (-12.4, -65.0, -13.4), 3),
                           (21, (7.5, -76.2, -13.4), 0)):          # (the ramp's own heights; not from under it)
        dc_ = framed(fighter([])[0])
        dc_.s["goal"] = drive.GOALS.index(goal_)
        assert len(dc_.cover(in_world(dc_, at_)) or ()) == n_, (goal_, at_)
    dc_, sentc_, logc_ = fighter([])
    framed(dc_).s["goal"] = drive.GOALS.index(41)
    at_, by_, to_ = (in_world(dc_, q) for q in ((20.8, -45.2, -4.0),) + drive.COVER_17[0][0])
    dc_.s.update({"vit_now": (30.0, 70.0, 1.0, 0.3), "trail": [at_], "trail_full": [True],
                  "actors": [(0, 60, 3, in_world(dc_, (24.7, -43.2, -4.0)), 3)]})
    assert dc_.shield(1.0, 1000, at_, ahead) and "out of sight at (+17.75 -43.20 z-4.00)" in " ".join(logc_), logc_
    assert [math.dist(a, b) < 0.001 for a, b in zip(dc_.s["retreat_path"], (by_, to_))] == [True, True], dc_.s
    # (its body falling on the way: still there, not back to an older place of the trail)
    dc_.s.update({"vit_now": (30.0, 70.0, 0.6, 0.0), "pending": None, "trail": [here, at_], "trail_full": [True, True],
                  "retreat_i": 1})
    assert dc_.shield(1.5, 1050, at_, ahead) and "further back" not in " ".join(logc_), logc_
    assert len(dc_.s["retreat_path"]) == 2, dc_.s["retreat_path"]
    dc_.s.update({"vit_now": (30.0, 70.0, 1.0, 1.0), "pending": None})
    assert not dc_.shield(2.0, 1100, to_, ahead) and dc_.s["return"] == [by_, at_], dc_.s
    # (up the ramp before volume 21, its cover 2 over the unit: a place of the trail that high would be dropped)
    dc_, sentc_, logc_ = fighter([])
    framed(dc_).s.update({"goal": drive.GOALS.index(21), "vit_now": (30.0, 70.0, 1.0, 0.3), "trail_full": [True]})
    at_ = in_world(dc_, (8.4, -79.8, -6.2))
    dc_.s["trail"] = [at_]
    assert dc_.shield(1.0, 1000, at_,
                      ahead) and len(dc_.s["retreat_path"]) == 2 and dc_.s["pending"]["why"] == "away", (
        dc_.s, logc_)
    dc_.s["retreat_cover"] = False
    assert not dc_.retreat_step(1100, at_, ahead) and not dc_.s["retreat_path"], dc_.s
    # a retreat's place not reached is skipped, and with it the others as high where it is up over the unit
    for up_, left_ in ((0.5, [(1.0, 5.0, 0.0)]), (0.1, [(3.0, 0.0, 0.1), (1.0, 5.0, 0.0), (4.0, 0.0, 0.1)])):
        path_ = [(2.0, 0.0, up_), (3.0, 0.0, up_), (1.0, 5.0, 0.0), (4.0, 0.0, up_)]
        drive.Driver.skip_place(path_, here)
        assert path_ == left_, (up_, path_)
    # an enemy that comes up while the view is still far off up or down is stepped back from meanwhile
    for away, steps in ((1.4, 1), (3.0, 0)):
        dt_, sentt, logt = fighter([(0, 62, 3, (away, 0.0, 0.25), 1)])
        assert dt_.fight(1.0, 1000, here, at(0, -70)) and dt_.s.get("tilt"), logt
        assert sum(l.startswith("+0 stick left -") for l in sentt) == steps == dt_.s["fight"].get("steps", 0), sentt
        assert not steps or sentt[-1] == "+10t stick left 0 0", sentt
    # pushes that go back and forth between two spots and bring the unit no nearer: after four the
    # way's later place nearest the unit, and in the end the way is given up for the search
    dk, sentk, logk = fighter([], face=-1)
    dk.hints = {9: [(5.0, 0.0), (9.0, 3.0), (1.0, 2.0), (4.0, 4.0)]}
    dk.s.update({"goal": drive.GOALS.index(9), "moved_once": True, "hint_i": 0, "hint_fail": 0})
    for k in range(60):
        dk.approach(9, far_box, (0.58 * (k % 2), 0.0, 0.0), ahead, 1000 + 100 * k, 1.0 * k)
        assert k > 5 or dk.s["hint_i"] == (2 if k == 5 else 0), (k, dk.s["hint_i"], logk)
        if dk.s.get("hint_off"):
            break
    assert dk.s.get("hint_off") and dk.s["hint_skips"] == {9: 2}, (dk.s.get("hint_skips"), logk)
    # on the platform before volume 21, at its lower end: 150 ticks, then a run off it; none while it is on its way or once
    # the unit is off it (a run was taken back up in a fight there)
    dp_, sentp_, logp_ = fighter([])
    framed(dp_).s["goal"] = drive.GOALS.index(21)
    for tick_, at_, runs_ in ((1000, (1.9, -70.8, -13.0), False), (1149, (1.9, -70.8, -13.0), False),
                              (1160, (1.9, -70.8, -12.1), False), (1170, (1.9, -70.8, -13.0), False),
                              (1319, (1.0, -70.8, -13.0), False), (1321, (1.0, -70.8, -13.0), True),
                              (1400, (-3.0, -67.2, -13.0), True), (1530, (-5.6, -67.6, -13.0), False)):
        assert dp_.rush(1.0, tick_, in_world(dp_, at_), 21, None) == runs_, (tick_, logp_)
    assert "150 ticks on the platform at its lower end" in " ".join(logp_), logp_
    # blocked before a place with one of another line much nearer: on from that one, by the way's own order (a run: from
    # the weapons south of the doorway before volume 41 a corner stands before the place past it)
    dk, sentk, logk = fighter([], face=-1)
    framed(dk).hints = drive.HINTS
    at_ = in_world(dk, (19.55, -47.4, -4.04))
    dk.s.update({"goal": drive.GOALS.index(41), "moved_once": True, "hint_i": 11, "hint_fail": 0, "hint_line": 0})
    for k in range(12):
        dk.approach(41, far_box, at_, ahead, 1000 + 100 * k, 1.0 * k)
        if dk.s.get("rejoins"):
            break
    assert dk.s["rejoins"] == {41: 1} and dk.s["hint_line"] == 1 and k <= 5 and \
        drive.LEADS[41][0][0][dk.s["hint_i"]][:2] == (18.95, -47.6), (k, dk.s, logk)
    # a place marked "jump", a landing about 1.0 up: never where the walk takes up a way; one push from
    # the place before it, crouched in the air; not up, back to that place for another run at it, twelve times;
    # up, or past it, on from the later place nearest the unit
    up_way = [(0.0, 0.0, 0.0), (0.0, 3.0, 0.0), (1.5, 3.0, 1.0, "jump"), (3.0, 3.0, 1.3), (6.0, 3.0, 1.6)]
    du, sentu, logu = fighter([], face=-1)
    du.hints = {9: up_way}
    assert du.nearest_point(up_way, (1.5, 2.9, 1.0)) == 3 and du.nearest_point(up_way, (1.4, 3.0, 0.0)) == 1
    du.s.update({"goal": drive.GOALS.index(9), "moved_once": True})
    for k in range(12):
        du.approach(9, far_box, (0.0, 3.0, 0.0), ahead, 1000 + 200 * k, 1.0 * k)
        assert du.s["hint_i"] == 2 and du.s["pending"]["up"], (k, du.s["hint_i"], logu)
        assert sentu[-4:-1] == ["+0 stick left -0.000 1.000", "+3t press a-button 4t", "+6t press left-thumb 24t"], sentu
        du.approach(9, far_box, (1.5, 3.0, 0.0), ahead, 1100 + 200 * k, 1.0 * k)
        assert du.s.get("hint_off") if k == 11 else du.s["hint_i"] == 1, (k, du.s, logu)
    for at_, next_ in (((1.4, 3.1, 1.0), 3), ((3.1, 3.0, 1.3), 4), ((1.4, 3.1, 0.5), 1)):
        du, sentu, logu = fighter([], face=-1)
        du.hints = {9: up_way}
        du.s.update({"goal": drive.GOALS.index(9), "moved_once": True, "hint_i": 2, "hint_fail": 0,
                     "pending": {"t0": 900, "n": 25, "from": (0.0, 3.0, 0.0), "target": (1.5, 3.0), "why": "hint",
                                 "up": True}})
        # (over the landing 37 ticks after the jump's start it may still be in the air: not judged until 50)
        du.approach(9, far_box, (1.0, 3.0, 1.3), ahead, 937, 0.9)
        assert du.s["hint_i"] == 2 and "pending" in du.s and not sentu, (at_, du.s["hint_i"], logu)
        du.approach(9, far_box, at_, ahead, 1000, 1.0)
        assert du.s["hint_i"] == next_, (at_, du.s["hint_i"], logu)
    # (the run-up's place 0.3 away at the unit's height is not one it is under: a short push at it, no try used up; 1.0
    # over the unit it is)
    for z_, tries_ in ((0.0, 0), (-1.0, 1)):
        du, sentu, logu = fighter([], face=-1)
        du.hints = {9: up_way}
        du.s.update({"goal": drive.GOALS.index(9), "moved_once": True, "hint_i": 1, "hint_fail": 0})
        du.approach(9, far_box, (0.0, 2.7, z_), ahead, 1000, 1.0)
        assert du.s.get("hint_restarts", 0) == tries_ and du.s["pending"]["aim"], (z_, du.s["pending"], logu)
    # at the edge over a place at the foot of a drop the unit walks slowly on, ten times at most, and not back
    for from_, y_, z_, on_ in ((0.0, 0.0, 0.0, True), (-2.0, 0.0, 0.0, False), (0.0, 0.0, -2.0, False),
                               (0.0, -2.0, 0.0, False)):               # (the last a ramp, not a drop)
        du, sentu, logu = fighter([], face=-1)
        du.hints = {9: ((0.0, y_, from_), (0.0, 1.0, -2.0), (0.0, 4.0, -2.0))}
        du.s.update({"goal": drive.GOALS.index(9), "moved_once": True, "hint_i": 1, "hint_fail": 0})
        du.approach(9, far_box, (0.0, 0.7, z_), ahead, 1000, 1.0)
        assert (du.s.get("drops") == 1 and du.s["hint_i"] == 1 and "slowly on to the edge" in logu[-1]) == on_, (
            du.s, logu)
        assert not on_ or math.dist(du.s["pending"]["target"][:2], (0.0, 0.9)) < 0.001 and (
            sentu[-2:] == ["+0 stick left -0.500 0.000", "+8t stick left 0 0"]), (du.s["pending"], sentu)
        if on_:                 # (no push more once it falls)
            du.approach(9, far_box, (0.0, 0.9, -0.7), ahead, 1030, 1.0)
            assert du.s.get("drops") == 1 and "pending" not in du.s and len(sentu) == 2, (du.s, sentu)
    # and before it, from 0.45 to 1.5 off, the pushes at such a place are at half the pace and end 0.35 before it, with
    # no jump; further off, or at a ramp's foot, they are the usual ones
    for from_, y_, z_, at_, slow_ in ((0.0, 0.0, 0.0, 0.3, True), (0.0, 0.0, 0.0, -0.4, True),
                                      (0.0, 0.0, 0.0, -0.7, False), (0.0, -2.0, 0.0, 0.3, False)):
        du, sentu, logu = fighter([], face=-1)
        du.hints = {9: ((0.0, y_, from_), (0.0, 1.0, -2.0), (0.0, 4.0, -2.0))}
        du.s.update({"goal": drive.GOALS.index(9), "moved_once": True, "hint_i": 1, "hint_fail": 0})
        du.approach(9, far_box, (0.0, at_, z_), ahead, 1000, 1.0)
        go_, stop_ = sentu[-2:]
        n_ = int(stop_[1:].split("t ")[0])
        assert go_.split()[3:] == (["-0.500", "0.000"] if slow_ else ["-1.000", "0.000"]), (at_, sentu)
        assert not slow_ or 0.5 * drive.SPEED * n_ <= max(1.0 - at_ - 0.3, 0.2), (at_, sentu)
    # in a run (where the process is known) every batch of lines begins with a mark of its own, at the moment it is read,
    # so that it does not wait for the batch before it
    du, sentu, logu = fighter([], face=-1)
    du.send(["+0 drop"])
    du.pid = 1
    du.send(["+0 stick left 0 1", "+66t stick left 0 0"])
    du.send(["+0 drop", "+0 down right-trigger"])
    du.send(["+30t press a-button 4t"])
    du.send(["level5 mark"])
    assert sentu == ["+0 drop", "now mark", "+0 stick left 0 1", "+66t stick left 0 0", "now mark", "+0 drop",
                     "+0 down right-trigger", "now mark", "+30t press a-button 4t", "level5 mark"], sentu
    # a run that is on goes on over the goal passed, its time begun anew, but not to one that is fought for
    for goal_, on_ in ((1031, True), (1037, False)):
        du, sentu, logu = fighter([], face=-1)
        du.s.update({"fourth": True, "goal": drive.GOALS4.index(goal_), "rush": 400, "rush_for": 500,
                     "passed": []})
        du.passed(10.0, 800, (0.0, 0.0, 0.0), "test")
        assert (du.s.get("rush") == 800) == on_ and ("rush_for" in du.s) == on_, (goal_, du.s)
    assert drive.GOALS4[drive.GOALS4.index(1037) + 1] in drive.FIGHT_FOR
    # a way given up as blocked, and the walk straight at the volume ended too: the way again from a later place of it
    # within 3.0, twice a goal, and only then the search
    for after_, again_, taken_ in ((((0.0, 1.0, 0.0), (0.0, 2.5, 0.0), (0.0, 9.0, 0.0)), 0, 2),
                                   (((0.0, 1.0, 0.0), (0.0, 6.5, 0.0)), 0, None),
                                   (((0.0, 1.0, 0.0), (0.0, 2.5, 0.0)), 2, None)):
        du, sentu, logu = fighter([], face=-1)
        du.hints = {9: ((0.0, 0.0, 0.0),) + after_}
        du.s.update({"goal": drive.GOALS.index(9), "moved_once": True, "hint_i": 1, "hint_fail": 3, "detours": 2,
                     "straight_fail": 2, "again": {9: again_}})
        for k in range(3):
            du.approach(9, far_box, (0.0, 0.3, 0.0), ahead, 1000 + 100 * k, 1.0 + k)
            if du.s["again"][9] > again_:
                break
        if taken_:
            assert du.s["hint_i"] == taken_ and "search" not in du.s and "hint_off" not in du.s and not k, (du.s, logu)
        else:
            assert "search" in du.s and du.s["again"] == {9: again_}, (du.s, logu)
    # a second way onto a known way: from the save north of volume 2's room the line that begins there, from
    # the walk south of it the way's own
    for start_, line_, first_ in (((42.4, -28.4, -4.0), 1, (41.4, -28.9)), ((39.6, -41.1, -4.0), 0, None)):
        d4, sent4, log4 = fighter([], face=-1)
        d4.approach(2, far_box_2, start_, ahead, 100, 1.0)
        assert d4.s["hint_line"] == line_, (start_, d4.s["hint_line"])
        if first_:
            assert d4.s["pending"]["target"] == first_, d4.s["pending"]
    # (a way that gains its second line in a going run: the walk was on it with no line chosen yet)
    d4.s.pop("hint_line")
    d4.s["hint_i"] = 0
    d4.approach(2, far_box_2, (39.6, -41.1, -4.0), ahead, 300, 2.0)
    assert d4.s["hint_line"] == 0
    for g_, leads_ in drive.LEADS.items():
        assert all(0 <= j_ < len(drive.HINTS[g_]) and lead_ for lead_, j_ in leads_), g_
    # a crawling game (under pace_low ticks a second for 20 seconds): the view is turned away, once in 30
    # seconds, and not in a game at its usual pace
    sentp = []
    dp = drive.Driver(sentp.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
    assert not any(dp.pace(100.0 + k, 5000 + 10 * k) for k in range(40)) and not sentp
    turned = [dp.pace(140.0 + k, 5400 + k) for k in range(50)]
    assert turned.count(True) == 2 and turned.index(True) >= 14, turned
    assert sentp == ["+0 stick right 0.75 0", "+12t stick right 0 0"] * 2, sentp
    # a unit off the side of a known way's stair goes back to the way's nearest place on its own floor, not to a push
    # at the place above it; one on the way's line below its next place does not; and one down on the low floor takes
    # the line up from there
    ds_, logs_ = drive.Driver([].extend, lambda: "", lambda t: None, [], drive.parse_opts([])), []
    ds_.log, ds_.s["origin"], ds_.s["fa"], ds_.s["passed"] = logs_.append, (0.0, 0.0, 0.0), 0.0, [(42, 10)]
    way17 = drive.HINTS[17]
    assert way17[7] == (17.2, -49.3, -4.5) and ds_.off_side(way17, 7, (17.0, -48.37, -5.5)) and \
        not ds_.off_side(way17, 7, (18.8, -48.95, -5.4)) and not ds_.off_side(way17, 7, (17.0, -48.6, -4.6))
    ds_.s.update(hint_i=7, hint_fail=0, hint_line=0)
    ds_.push((17.0, -48.37, -5.5), (1.0, 0.0, 0.0), (17.2, -49.3), 6, 100, "hint")
    box17 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (19.0, -46.0, -4.0), (4.0, 4.0, 1.4))
    assert not ds_.approach(17, box17, (17.0, -48.4, -5.5), (1.0, 0.0, 0.0), 200, 5.0)
    assert ds_.s["hint_i"] == 4 and any("beside and below" in l for l in logs_), (ds_.s["hint_i"], logs_)
    for k in ("hint_i", "hint_line", "pending"):
        ds_.s.pop(k, None)
    ds_.approach(17, box17, (23.93, -44.83, -7.0), (1.0, 0.0, 0.0), 300, 6.0)
    assert ds_.s["hint_line"] == 1 and "from its point 3 of 20" in "".join(logs_), logs_
    # fallen off volume 39's platform on the way to 18: by the line that goes back to the jump up to it, and on the
    # platform by the way itself
    box18 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (19.0, -68.0, -2.0), (3.0, 3.0, 1.4))
    for start_, line_, said_ in (((25.0, -62.0, -2.5), 0, False), ((31.4, -62.5, -4.0), 1, True)):
        ds_.s.pop("pending", None)
        ds_.s.update(hint_i=4, hint_fail=0, hint_line=0, goal=drive.GOALS.index(18))
        del logs_[:]
        ds_.approach(18, box18, start_, (1.0, 0.0, 0.0), 400 + 100 * line_, 6.5)
        assert ds_.s["hint_line"] == line_ and any("fallen under the known way" in l for l in logs_) == said_, logs_
    assert ds_.s["hint_i"] == 1 and drive.LEADS[18][0][0][1][:2] == (31.9, -58.5), ds_.s["hint_i"]
    for k in ("hint_i", "hint_line", "pending"):
        ds_.s.pop(k, None)
    ds_.s["goal"] = drive.GOALS.index(17)
    # a known way given up for the search is tried again after 1,200 ticks of it, and the search then goes on with
    # what it had found
    ds_.s.update(search=ds_.new_search((20.0, -42.0, -6.2)), hint_off=True, hint_i=7, detours=2, hint_line=0)
    ds_.s["search"].update(goal=17, steps=40)
    ds_.s.pop("pending", None)
    ds_.approach(17, box17, (20.0, -42.0, -6.2), (1.0, 0.0, 0.0), 1000, 7.0)
    kept_ = ds_.s["search"]
    ds_.s.pop("pending", None)
    ds_.approach(17, box17, (20.0, -42.0, -6.2), (1.0, 0.0, 0.0), 2100, 8.0)
    assert ds_.s["search"] is kept_ and ds_.s["hint_off"]
    ds_.s.pop("pending", None)
    ds_.approach(17, box17, (20.0, -42.0, -6.2), (1.0, 0.0, 0.0), 2300, 9.0)
    assert "search" not in ds_.s and "hint_off" not in ds_.s and "the known way again" in "".join(logs_), logs_[-3:]
    assert ds_.s["hint_line"] == 1, "the line is chosen anew"
    ds_.s.update(hint_off=True, straight_fail=2)
    ds_.s.pop("pending", None)
    ds_.approach(17, box17, (20.0, -42.0, -6.2), (1.0, 0.0, 0.0), 2400, 9.5)
    assert ds_.s["search"] is kept_ and "search_kept" not in ds_.s and kept_["steps"] >= 40
    # three enemies in range that see the unit begin a fight before the first hit, two or three that do not see it do
    # not; and one within 12 that sees it brings the quick samples
    for sights_, begun_ in (((3, 2, 1), True), ((3, 2), False), ((3, 2, 0), False), ((3, 2, -1), False),
                            ((3, 2, None), False)):
        df_, sentf_, logf_ = fighter([(k, 13, 3, (5.8 + k, 0.5 * k, 0.0), v) for k, v in enumerate(sights_)])
        assert bool(df_.fight(1.0, 1000, here, ahead)) == begun_, (sights_, logf_)
        df_.sampler = type("Every", (), {"every": 0.12})()
        df_.sample_rate(1000)
        assert df_.sampler.every == (0.12 if begun_ else 1.0)
        row = drive.actor_specs(0)
        df_.s["fight"] = {}
        df_.actors(2.0, 1100, {drive.TEAM: 1, row[0]: 1, row[2]: 13, row[3]: struct.pack("<3f", 11.0, 0.0, 0.0),
                               row[4]: 3}, here, ahead)
        assert "seen_at" not in df_.s, df_.s      # (its sight of the unit unread)
        df_.s["seen_at"] = 1090
        df_.sample_rate(1100)
        assert df_.sampler.every == 0.12
        df_.sample_rate(1300)
        assert df_.sampler.every == 1.0
    # ticks lost by a set back are no slow view
    lost = [dp.pace(300.0 + k, 9000 + 20 * k - (300 if k >= 10 else 0)) for k in range(24)]
    assert not any(lost), lost
    # after a retreat: forward again along the places it went back by, then the way from its nearest place
    outr = []
    db = drive.Driver(outr.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
    db.s["origin"], db.s["fa"] = (0.0, 0.0, 0.0), 0.0
    assert not db.returning(100, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
    db.s["return"], db.s["return_from"], db.s["hint_i"] = [(1.0, 0.0, 0.0), (2.0, 0.0, 0.0)], 100, 7
    assert db.returning(100, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and outr[-2] == "+0 stick left -0.000 1.000", outr
    db.s.pop("pending")
    assert db.returning(130, (1.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and db.s["return"] == [(2.0, 0.0, 0.0)]
    db.s.pop("pending")
    assert not db.returning(160, (2.0, 0.1, 0.0), (1.0, 0.0, 0.0)) and "return" not in db.s and "hint_i" not in db.s
    # a way file in port/winplay's form: its ways replace the driver's, its avoid lines add to the option's
    wf = os.path.join(work, "ways.txt")
    with open(wf, "w") as f:
        f.write("# made up\nlevel 52\nstart 1 2 3 4\nstand 28  1 1 -2\nway 12  1 2 -2  3 4 -2\n"
                "way 12  5 6 -2\nhold 13  global 21 not 0  most 600\nway 0  7 8 -4\navoid 0  9 9 1.5\n")
    ways, avoid = drive.read_ways(wf)
    assert ways == {12: [(1, 2), (3, 4), (5, 6)], 0: [(7, 8)]} and avoid == [(9, 9, 1.5)], (ways, avoid)
    dw = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts(["ways=" + wf]))
    assert dw.hints[12] == [(1, 2), (3, 4), (5, 6)] and dw.hints[13] == drive.HINTS[13]
    assert (9, 9, 1.5) in dw.o["avoid"] and drive.DEFAULTS["avoid"][0] in dw.o["avoid"]
    # a way's place with a height: the nearest place counts the height 4 times
    dw.s["origin"], dw.s["fa"] = (0.0, 0.0, 0.0), 0.0
    assert dw.nearest_point([(0.0, 0.0, -3.0), (3.0, 0.0, -4.0)], (0.1, 0.0, -4.0)) == 1
    assert dw.nearest_point([(0.0, 0.0, -3.0), (3.0, 0.0, -4.0)], (0.1, 0.0, -3.1)) == 0
    assert dw.nearest_point([(0.0, 0.0), (3.0, 0.0, -4.0)], (0.1, 0.0, -4.0)) == 0
    # a unit under a way's place again and again: four tries from the nearest place, then the way is given
    # up for the search
    logu = []
    du = drive.Driver(lambda l: None, lambda: "", logu.append, [], drive.parse_opts([]))
    du.s["origin"], du.s["fa"] = (0.0, 0.0, 0.0), 0.0
    far_box = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (30.0, 30.0, -1.0), (2.0, 2.0, 2.0))
    for k in range(6):
        du.s.pop("pending", None)
        du.approach(99, far_box, (1.2, 0.0, 0.0), (1.0, 0.0, 0.0), 100 * k, 1.0 * k, {99: [(1.0, 0.0, -2.0)]})
    assert du.s.get("hint_off") and du.s["hint_restarts"] == 4, du.s
    assert sum("under or over the known way's point" in t for t in logu) == 4 and \
        any("is blocked before its point 1" in t for t in logu), logu
    with open(wf, "a") as f:
        f.write("way 7  1 2\n")
    for bad in (["ways=" + wf], ["ways=" + os.path.join(work, "none.txt")]):
        try:
            drive.parse_opts(bad)
            raise AssertionError("a bad way file was taken: %s" % bad)
        except (ValueError, OSError):
            pass
    for bad in (["nothing=1"], ["stand13=1"], ["avoid=1,2"], ["cell"]):
        try:
            drive.parse_opts(bad)
            raise AssertionError("a bad driver option was taken: %s" % bad)
        except ValueError:
            pass
    assert drive.step_ticks(first) == (825.0, 90, True)
    assert drive.level5_ticks(kept) == 340
    # the second level ended before the driver's part: every held part goes back at once
    d2 = drive.Driver(lambda lines: sent2.extend(lines), lambda: "", lambda text: None, held, drive.parse_opts([]))
    sent2 = []
    d2.s["l2"] = {"phase": "wait"}
    d2.sample(900.0, 5, {drive.VOLUMES: 52}, None)
    assert sent2 == [l for l in held if not l.startswith("#")] and not d2.held, sent2
    # the device test passed (script 72) with given-back presses still to come: they are dropped 20 ticks later
    # and the walk to volume 0 begins; before script 72 they are waited for
    for script_, dropped in ((70, False), (72, True)):
        sent9 = []
        d9 = drive.Driver(sent9.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
        d9.s["l2"] = {"phase": "wait0", "until_line": 50, "still": 0, "last0": None}
        d9.s["origin"], d9.s["fa"], d9.s["l2_script"], d9.made_line = (0.0, 0.0, 0.0), 0.0, script_, 10
        toy = ToyWorld(drive, "")
        toy.level = 2
        for k in range(4):
            d9.level2_lift(1000.0 + k, 3000 + 12 * k, toy.reads(), tuple(toy.pos), (1.0, 0.0, 0.0))
        assert ("+0 drop" in sent9) == dropped and (d9.s["l2"]["phase"] == "walk0") == dropped, (script_, sent9)
    # inside volume 3 for a sample, then carried off by the car: the driver gives back at once, not before
    sent3, log3 = [], []
    d3 = drive.Driver(lambda lines: sent3.extend(lines), lambda: "", log3.append, ["level5 mark"],
                      drive.parse_opts([]))
    d3.s["l2"], d3.s["origin"], d3.s["fa"] = {"phase": "walk3", "z0": 0.0}, (0.0, 0.0, 0.0), 0.0
    toy = ToyWorld(drive, "")
    toy.level = 2
    for i, (place, gone) in enumerate((((-4.75, 4.75, 3.94), False), ((-1.5, 4.75, 3.94), False),
                                       ((5.0, 4.75, 3.94), True))):
        toy.pos = list(place)
        d3.sample(1000.0 + i, 3000 + 30 * i, toy.reads(), None)
        assert (d3.s["l2"]["phase"] == "done") == gone and ("level5 mark" in sent3) == gone, (place, sent3, log3)
    assert sent3[-1] == "level5 mark" and any("the ride has begun" in t for t in log3), (sent3, log3)


class ToyAim:
    """A made-up fight for drive.py's aim, with no game: a view that the look stick turns by the game's own rule (its
    dead zone, its stretch, a made-up curve and speeds, a hold that speeds it up), a target that walks round the unit
    and changes its way, and the followed script read every 0.05 s, its lines made at their times. on() is the share
    of the time the view is on the target, and the share the trigger is held with it there."""

    CURVE, THRESHOLD, RAMPS, SPEED = [0.0, 0.07, 0.15, 0.35, 1.0], 0.9, ((0.4, 2.0), (0.4, 1.6)), (120.0, 60.0)

    def __init__(self, drive, seed, rule=True, fps=27.0, slow=0.0):
        import random
        self.d, self.rnd, self.rule, self.fps, self.slow = drive, random.Random(seed), rule, fps, slow
        self.wait, self.steps, self.made, self.sent, self.told = [], [], 0, 0, []
        # (here a step made turns the view in the same frame: half a frame before the time it is made at, not after it)
        self.driver = drive.Driver(self.send, lambda: "", lambda t: None, [], drive.parse_opts(["aim_frames=-0.5"]))
        self.driver.s.update(origin=(0.0, 0.0, 0.0), fa=0.0, team=1, vit_now=(1, 1, 1, 0.6), goal=0, passed=[])
        self.yaw, self.pitch, self.held = self.rnd.uniform(-170, 170), self.rnd.uniform(-20, 20), [0.0, 0.0]
        self.stick, self.feet, self.trigger, self.pos = (0.0, 0.0), (0.0, 0.0), False, [0.0, 0.0, 0.0]

    def send(self, lines):
        self.wait.extend(lines)
        self.sent += len(lines)
        return self.sent

    @staticmethod
    def stretched(drive, x, y):
        """The two axes as the game has them after its dead zone and both its stretches (input_apply_layouts, 185be0)."""
        x, y = (0.0 if abs(v) <= drive.STICK_DEAD else
                math.copysign((abs(v) - drive.STICK_DEAD) / (1.0 - drive.STICK_DEAD), v) for v in (x, y))
        if x or y:
            by = math.hypot(x, y) / max(abs(x), abs(y))
            x, y = (max(-1.0, min(1.0, v * by)) for v in (x, y))
        if abs(x) > 0.1 and abs(y) > 0.1:
            slope = min(abs(x), abs(y)) / max(abs(x), abs(y))
            x, y = (max(-1.0, min(1.0, v * math.sqrt(1.0 + slope * slope))) for v in (x, y))
        return x, y

    def lines(self, t):
        at = t
        for l in self.wait:
            w = l.split()
            at += float(w[0][1:-1]) / min(self.fps, 30.0) if w[0].endswith("t") else float(w[0][1:])
            self.made += 1
            self.steps.append((at, self.made, w[1:]))
        del self.wait[:]

    def make(self, t):
        for step in sorted(self.steps):
            if step[0] > t or step not in self.steps:
                continue
            self.steps.remove(step)
            w = step[2]
            self.told.append((step[1], t))
            if w[0] == "drop":
                self.steps = [q for q in self.steps if q[1] > step[1] or q[2][0] == "let"]
            elif w[:2] == ["stick", "right"]:
                self.stick = (float(w[2]), float(w[3]))
            elif w[:2] == ["stick", "left"]:
                self.feet = (float(w[2]), float(w[3]))
            elif w[-1] != "4t" and w[1] == "right-trigger":
                self.trigger = w[0] in ("down", "press")
                if w[0] == "press":                 # (its release stays, whatever is dropped)
                    self.steps.append((step[0] + int(w[2][:-1]) / min(self.fps, 30.0), 0, ["let", "right-trigger"]))

    def on(self, seconds=6.0):
        d, rnd = self.d, self.rnd
        look = d.Look(self.CURVE, self.THRESHOLD, self.RAMPS, self.SPEED)
        far, round_, way, t, tick = rnd.uniform(2.5, 7.0), rnd.uniform(-3, 3), 1, 0.0, 1000.0
        sample, read, good, fired, pace = 0.0, 0.0, 0.0, 0.0, []
        while t < seconds:
            dt = rnd.uniform(0.8, 1.25) / self.fps
            t, tick = t + dt, tick + min(1.0, dt * 30.0)
            way = rnd.choice((-1, 0, 1)) if rnd.random() < 0.7 * dt else way
            round_ += way * 1.2 * min(1.0, self.fps / 30.0) * dt / far      # (the game's ticks, not the clock)
            target = (far * math.cos(round_), far * math.sin(round_), 0.0)
            if t >= read:
                read = t + 0.05
                self.lines(t)
            self.make(t)
            flat = math.dist(target, self.pos)
            off = (math.degrees(math.atan2(target[1] - self.pos[1], target[0] - self.pos[0])) - self.yaw + 180.0) % 360.0 - 180.0
            y, step = math.radians(self.yaw), d.SPEED * min(1.0, dt * 30.0)
            self.pos[0] += step * (self.feet[1] * math.cos(y) + self.feet[0] * math.sin(y))
            self.pos[1] += step * (self.feet[1] * math.sin(y) - self.feet[0] * math.cos(y))
            for k, v in enumerate(self.stretched(d, *self.stick)):
                self.held[k], was = (self.held[k] + dt, self.held[k]) if abs(v) >= self.THRESHOLD else (0.0, 0.0)
                turn = look.turn(k, v, dt, was) * (1.0 if v > 0 else -1.0) * (1.0 - self.slow * (abs(off) < 8.0))
                if k == 0:
                    self.yaw -= turn
                else:
                    self.pitch = max(-85.0, min(85.0, self.pitch + turn))
            off = (math.degrees(math.atan2(target[1] - self.pos[1], target[0] - self.pos[0])) - self.yaw + 180.0) % 360.0 - 180.0
            high = math.degrees(math.atan2(-0.25, flat)) - self.pitch
            hit = abs(off) < math.degrees(math.atan2(0.22, flat)) and abs(high) < math.degrees(math.atan2(0.35, flat))
            good, fired = good + dt * hit, fired + dt * (hit and self.trigger)
            pace.append((t, tick))
            if t >= sample:
                sample, dr = t + max(0.12, 4.0 / min(self.fps, 30.0)), self.driver
                y, p = math.radians(self.yaw), math.radians(self.pitch)
                dr.s.update(pace=pace[-150:], hit_at=int(tick), actors=[(0, 60, 3, target, 3, 2.0 - 0.2 * fired)],
                            view=(self.yaw, self.pitch) if self.rule else None)
                dr.look, dr.look_held, dr.now = look if self.rule else None, tuple(self.held), t
                dr.steps_made(t, self.told)
                del self.told[:]
                dr.fight(t, int(tick), tuple(self.pos), (math.cos(y) * math.cos(p), math.sin(y) * math.cos(p),
                                                        math.sin(p)))
        return good / seconds, fired / seconds


@check
def driver_look_rule():
    drive = load_drive()
    assert all(w in drive.WATCHES for w in drive.LOOK_READS)
    # the rule from its reads: a curve of 6 values out of 8 read, the thresholds and ramps, the speeds; None unread
    curve = [0.0, 0.1, 0.2, 0.4, 0.7, 1.0]
    reads = {drive.LOOK_COUNT: 6, drive.LOOK_RAMPS[0]: struct.pack("<3f", 0.875, 0.5, 2.0),
             drive.LOOK_RAMPS[1]: struct.pack("<2f", 0.25, 1.5), drive.LOOK_SPEED: struct.pack("<2f", 100.0, 50.0),
             drive.LOOK_CURVE[0]: struct.pack("<4f", *curve[:4]),
             drive.LOOK_CURVE[1]: struct.pack("<4f", curve[4], curve[5], float("nan"), 9.0)}
    look = drive.Look.read(reads)
    assert look and len(look.curve) == 6 and look.threshold == 0.875 and look.ramps == ((0.5, 2.0), (0.25, 1.5)), look
    assert abs(look.share(0.5) - 0.3) < 1e-6 and abs(look.share(1.0) - 1.0) < 1e-6 and look.share(0.0) == 0.0
    for k in reads:
        assert drive.Look.read({a: b for a, b in reads.items() if a != k}) is None, k
    assert drive.Look.read({}) is None and drive.Look.read(dict(reads, **{drive.LOOK_COUNT: 40})) is None
    # what a push turns: 100 degrees a second at full, twice that after half a second held
    assert abs(look.turn(0, 1.0, 0.5) - 75.0) < 1e-6 and abs(look.turn(0, 1.0, 1.0) - 175.0) < 1e-6
    assert abs(look.turn(0, 1.0, 0.5, 0.5) - 100.0) < 1e-6 and abs(look.turn(1, 0.8, 1.0) - 35.0) < 1e-6
    # a push for both axes, through the stick, turns the view by both
    for want in ((90.0, 0.0), (10.0, -6.0), (-3.0, 20.0), (170.0, 10.0), (0.0, -40.0)):
        v, seconds = look.push(want[0], want[1], 0.12)
        got = ToyAim.stretched(drive, *look.stick(*v))
        for k in (0, 1):
            turned = math.copysign(look.turn(k, got[k], seconds), got[k])
            # (the hold's threshold is a step in what a push turns: a turn that falls into it goes a tenth too far)
            assert abs(turned - want[k]) < 0.12 * abs(want[k]) + 0.3, (want, v, got, turned)
    # a fight with it: the view is on a walking target most of the time and the trigger held then, and far longer than
    # by what single pushes teach; also with the view slowed by half near a target
    def share(**how):
        got = [ToyAim(drive, seed, **how).on() for seed in range(8)]
        return [sum(g[k] for g in got) / len(got) for k in (0, 1)]
    new, old, slowed = share(), share(rule=False), share(slow=0.5)
    assert new[0] > 0.45 and new[1] > 0.4 and new[1] > 3.0 * old[1] and slowed[1] > 0.4, (new, old, slowed)
    # on the move: a push ahead under way, an enemy on the left that sees the unit: the view turns at it, the feet go on
    # the same way in the world as it turns, and the trigger is held once it is on it; nothing before a jump, in a
    # fight or at one that does not see the unit, and the trigger is let go when there is none left
    def going(**state):
        out = []
        dm = drive.Driver(out.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
        dm.look, dm.look_held, dm.now = drive.Look(ToyAim.CURVE, ToyAim.THRESHOLD, ToyAim.RAMPS, ToyAim.SPEED), (0.0, 0.0), 5.0
        dm.s.update(origin=(0.0, 0.0, 0.0), fa=0.0, team=1, goal=0, passed=[], view=(0.0, -3.6), rounds=(60, 0),
                    pending={"t0": 100, "n": 20, "target": (9.0, 0.0, 0.0)}, actors=[(3, 60, 3, (0.0, 4.0, 0.0), 2, 2.0)])
        dm.s.update(state)
        return dm, out
    dm, out = going()
    assert dm.moving(106, (0.0, 0.0, 0.0)) and out[0] == "+0 drop" and "+0 stick left 0.000 1.000" in \
        [l.replace("-0.000", "0.000") for l in out] and not any("trigger" in l for l in out), out
    turn = [l for l in out if l.startswith("+0 stick right")]
    assert len(turn) == 1 and float(turn[0].split()[3]) < -0.9 and out[-1].endswith("stick left 0 0"), out
    del out[:]
    dm.s["view"], dm.now = (90.0, -3.6), 5.4
    assert dm.moving(110, (0.0, 0.0, 0.0)) and "+0 stick left 1.000 0.000" in [l.replace("-0.000", "0.000") for l in out] \
        and "+0 down right-trigger" in out and dm.s["trigger"], out
    assert not dm.face((9.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 1.0, 0.0), 111)
    del out[:]
    dm.s["actors"] = []
    assert not dm.moving(124, (0.0, 0.0, 0.0)) and out == ["+0 up right-trigger"] and not dm.s["trigger"], out
    for state in ({"pending": {"t0": 100, "n": 20, "target": (9.0, 0.0, 0.0), "careful": True}}, {"fight": {"on": True}},
                  {"actors": [(3, 60, 3, (0.0, 4.0, 0.0), 0, 2.0)]}, {"actors": [(3, 60, 1, (0.0, 4.0, 0.0), 3, 2.0)]}):
        dm, out = going(**state)
        assert not dm.moving(106, (0.0, 0.0, 0.0)) and not out, (state, out)
    # (nor on a way beside an edge, where the feet would follow the view off it)
    for name in drive.NO_SHOTS:
        dm, out = going(seventh=True, goal=drive.GOALS7.index(name), actors=[(3, 60, 4, (0.0, 4.0, 0.0), 2, 2.0)])
        assert dm.goals[dm.s["goal"]] == name and not dm.moving(106, (0.0, 0.0, 0.0)) and not out, (name, out)
        dm.s["goal"] = drive.GOALS7.index(4030)
        assert dm.moving(106, (0.0, 0.0, 0.0)) and out, name
    dm, out = going(rounds=(0, 40))
    assert not dm.moving(106, (0.0, 0.0, 0.0)) and out == ["+0 press y-button 4t"], out
    # a change of weapon made in a later game time (the level set back since) holds the next one back until forgotten
    dm, out = going(rounds=(0, 40), swapped=5000)
    dm.moving(106, (0.0, 0.0, 0.0))
    assert "+0 press y-button 4t" not in out, out
    dm.forget_later()
    del out[:]
    assert "swapped" not in dm.s and not dm.moving(107, (0.0, 0.0, 0.0)) and "+0 press y-button 4t" in out, out
    # one at arm's length, nothing left to fire and the shield gone: the feet go up to it for a blow, not away from it
    for rounds, up in (((0, 0), True), ((60, 0), False)):
        dm, out = going(rounds=rounds, pending=None, actors=[(3, 60, 3, (1.4, 0.0, 0.0), 2, 0.7)],
                        vit_now=(30.0, 70.0, 1.0, 0.1), hit_at=95, trail=[(-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)])
        dm.s["fight"] = dict(on=True, since=90, bursts=2, harm=0.0, dry=3, pushes=1, none=0, at_it=0, blows=0, steps=0)
        dm.aim_and_fire(dm.s["fight"], 100, (0.0, 0.0, 0.0), 0.0, -3.6, 1.4, dm.s["actors"][0], dm.s["actors"])
        feet = [float(l.split()[4]) for l in out if l.startswith("+0 stick left") and not l.endswith(" 0 0")]
        assert (bool(feet) and feet[-1] > 0.9) == up, (rounds, out)
    # a weapon that uses 3 rounds in a hold of 30 ticks fires once a pull, and is pulled every PULL ticks from then on,
    # whatever the samples' times; one that uses 12 is held
    # (an energy weapon's charge goes by hundredths, 1 to 4 in as long: held)
    for used, single, energy in ((3, True, False), (12, False, False), (0, False, False), (3, False, True)):
        dm, out = going(weapon=7, rounds=(60, 0), trigger=True, energy=energy)
        g, pulls = {}, []
        for tick in range(60, 100, 4):          # (put off at each sample: nothing is told by that)
            dm.trigger(g, tick, 3)
        for tick in range(100, 260, 4):
            dm.s["rounds"] = (60 - used * ((tick - 100) // 30), 0)
            lines = dm.trigger(g, tick, 0)
            assert not dm.single() or tick > 160, tick
            if tick >= 200:
                pulls += [tick + at for at, what in lines if what.startswith("down") and at < 4]
        assert dm.single() == single, used
        starts = [k for k in pulls if k - 4 not in pulls]           # (one under way is told again at the next sample)
        assert not single and len(pulls) == 15 or {b - a for a, b in zip(starts[1:], starts[2:])} == {
            drive.PULL} and len(starts) >= 3 and all(
            any(w.startswith("up") for _, w in dm.trigger(g, k, 0)) for k in (260, 264, 268)), (used, pulls)
    # the trigger is let go whatever ends the fight
    lines = []
    dr = drive.Driver(lines.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
    dr.s["trigger"] = True
    dr.send(["+0 drop", "+0 stick left 0 0"])
    assert lines == ["+0 drop", "+0 up right-trigger", "+0 stick left 0 0"] and not dr.s["trigger"], lines


@check
def driver_fourth_level():
    """The fourth level: its play told from the opening scene's end or from a kept save, its goals kept apart
    from the third level's rules, the stand between its first waves, the look at the gate, and its scripts' waits; and
    the rounds the unit takes with it to the third level's last group."""
    drive = load_drive()
    third = [g for g in drive.GOALS if isinstance(g, int)]
    fourth = [g for g in drive.GOALS4 if isinstance(g, int)]
    assert not set(third) & set(fourth) and all(drive.FOURTH <= g < drive.FOURTH + drive.VOLUMES4 for g in fourth)
    assert len(set(drive.GOALS4)) == len(drive.GOALS4) and drive.GOALS4[-1] == "end4"
    assert all(g in drive.HINTS and drive.DWELL[g] == 5 for g in fourth)
    # each way goes on from about where one before it ends (ways planned ahead have no hole between them)
    ends = [drive.YARD4]
    for g in fourth[1:]:
        way = drive.HINTS[g]
        assert min(math.dist(way[0][:2], e[:2]) for e in ends) < 13.0, (g, way[0])
        ends = (ends + [q[:3] for q in way])[-12:]
    assert set(drive.TOLD4) < set(fourth) and set(drive.TOLD4.values()) | {43, 44} <= set(drive.GLOBALS)

    def flat_box(place, half):
        return ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), tuple(c - half for c in place), (2 * half,) * 3)

    def world(at, tick_globals=(), boxes=(), fw=(1.0, 0.0, 0.0), more=()):
        r = {drive.VOLUMES: drive.VOLUMES4, drive.PLACE: struct.pack("<3f", *at), drive.FACING: struct.pack("<3f", *fw),
             drive.VITALITY: struct.pack("<4f", 30.0, 70.0, 1.0, 1.0)}
        r.update((drive.global_spec(n), int(n in tick_globals)) for n in drive.GLOBALS)
        for n, place, half in boxes:
            for field, v in zip(drive.BOX_FIELDS, flat_box(place, half)):
                r[drive.box_spec(n, field)] = struct.pack("<3f", *v)
        r.update(more)
        return r

    def driver(opts=()):
        sent, logs = [], []
        return drive.Driver(sent.extend, lambda: "", logs.append, [], drive.parse_opts(list(opts))), sent, logs

    start = drive.START4
    # the level after the third's end: nothing is sent in its opening scene; its play begins where the ticks go back
    d, sent, logs = driver()
    d.s.update({"play": 1.0, "lvl": 0.5, "goal": drive.GOALS.index("end"), "passed": [("last", 9000)], "max_tick": 60000,
                "origin": (60.49, -9.18, 7.01), "fa": 1.0, "arms": {(0, 0, 0): 5}, "fight": {"rate": {"x": 1}, "on": True}})
    d.sample(9.0, 60000, {drive.VOLUMES: 52})
    for sec, tick in ((10.0, 400), (11.0, 1500), (12.0, 2230)):
        d.sample(sec, tick, world(start))
        assert not sent and "fourth" not in d.s, (tick, logs)
    d.sample(13.0, 4, world(start))
    assert d.s["fourth"] and d.goals[d.s["goal"]] == drive.GOALS4[0] and d.s["fight"] == {"rate": {"x": 1}}, d.s
    assert "arms" not in d.s and "the fourth level's play begins (tick 4)" in logs[-1], logs
    assert math.dist(d.s["origin"], start) < 1e-6 and d.s["fa"] == 0.0 and d.past(46) and d.past("last")
    # after a skipped closing scene there is no opening scene, and the tick does not go back
    for opts, begun in (((), 500), (("skip=0",), 2500)):
        d, sent, logs = driver(opts)
        d.s.update({"play": 1.0, "lvl": 0.5, "goal": drive.GOALS.index("end"), "passed": [("last", 9000)],
                    "max_tick": 9500, "origin": (60.49, -9.18, 7.01), "fa": 1.0})
        d.sample(9.0, 9500, {drive.VOLUMES: 52})
        for tick in range(0, begun + 1, 100):
            d.sample(10.0 + tick / 30.0, tick, world(start))
            assert ("fourth" in d.s) == (tick >= begun), (tick, logs)
        assert "no opening scene" in " ".join(logs) and d.goals[d.s["goal"]] == drive.GOALS4[0], logs
    # from a kept save, at a goal by its name or its number; a goal that is not one is refused
    for word, goal in (("1079", 1079), ("waves4", "waves4"), ("gate4", "gate4"), ("1018", 1018)):
        d, sent, logs = driver(["resume=" + word])
        for sec, tick in ((1.0, 0), (2.0, 5), (3.0, 6000), (4.0, 6012)):
            assert "play" not in d.s
            d.sample(sec, tick, world((start[0] + 10.4, start[1] + 15.0, start[2] - 1.57)))
        assert d.goals[d.s["goal"]] == goal and [g for g, _ in d.s["passed"]] == list(
            drive.GOALS4[:drive.GOALS4.index(goal)]) and "from a kept save, at goal %s" % goal in logs[-1], logs
    try:
        drive.parse_opts(["resume=yard"])
        raise AssertionError("a goal that is none was taken")
    except ValueError:
        pass

    def at_goal(goal, at, **more):
        d, sent, logs = driver()
        d.s.update({"play": 1.0, "lvl": 0.5})
        d.begin4(1.0, 1000, at, goal, "a check")
        d.s["passed"] = [(g, 900) for g, _ in d.s["passed"]] or [("start", 900)]
        d.s.update(more)
        del sent[:], logs[:]
        return d, sent, logs
    # between the waves: a walk back to the yard's place from beside it, none on it; the script's global ends the waves
    yard = tuple(a + b for a, b in zip(start, drive.YARD4))
    d, sent, logs = at_goal("waves4", (yard[0], yard[1] - 5.0, yard[2]))
    d.waves4(2.0, 1010, (yard[0], yard[1] - 5.0, yard[2]), (0.0, 1.0, 0.0))
    assert any(l.startswith("+0 stick left") and l != "+0 stick left 0 0" for l in sent), sent
    # from the start's own floor: down into the yard by the known way before an enemy there is gone to, but to
    # one that is up there
    for foe, want in (((18.0, 18.8, -1.5), "yard"), ((2.0, 5.0, 0.1), "hunt")):
        d, sent, logs = at_goal("waves4", [a + b for a, b in zip(drive.START4, (6.1, 4.6, -0.33))], origin=drive.START4, fa=0.0,
                                vit_now=(30.0, 70.0, 1.0, 1.0), team=1, actors=[
                                    (3, 19, 3, [a + b for a, b in zip(drive.START4, foe)], 0, 1.0)])
        d.waves4(2.0, 9000, d.unframe((6.1, 4.6)) + (drive.START4[2] - 0.33,), (0.0, 1.0, 0.0))
        assert ("to the enemy" in "\n".join(logs)) == (want == "hunt") and sent, (foe, logs)
        assert want == "hunt" or "the known way to volume yard, from its point 1" in "\n".join(logs), logs
    d, sent, logs = at_goal("waves4", yard)
    d.waves4(2.0, 1010, yard, (0.0, 1.0, 0.0))
    assert not any(l.startswith("+0 stick left") and l != "+0 stick left 0 0" for l in sent), sent
    d.sample(3.0, 1100, world(yard))
    assert d.goals[d.s["goal"]] == "waves4"
    d.sample(4.0, 1200, world(yard, {43}))
    assert d.goals[d.s["goal"]] == "gate4" and "goal waves4 done" in logs[-1], logs
    # the gate: the view turned to it by look pushes and then left; its device or the script's global ends the wait
    gate = tuple(a + b for a, b in zip(start, drive.GATE4))
    toward = math.atan2(gate[1] - yard[1], gate[0] - yard[0])
    d, sent, logs = at_goal("gate4", yard, globals={43: 1})
    assert d.look_at(gate, yard, (math.cos(toward + 1.5), math.sin(toward + 1.5), 0.0), 1010)
    assert sent[0].startswith("+0 stick right ") and float(sent[0].split()[3]) > 0, sent       # (to the right)
    d, sent, logs = at_goal("gate4", yard, globals={43: 1})
    assert not d.look_at(gate, yard, (math.cos(toward + 0.1), math.sin(toward + 0.1), 0.0), 1010) and not sent, sent
    d.sample(5.0, 1300, world(yard, {43}, fw=(math.cos(toward), math.sin(toward), 0.0)))
    assert d.goals[d.s["goal"]] == "gate4" and "the view on the gate" in logs[-1], logs
    d.sample(6.0, 1400, world(yard, {43, 44}, fw=(math.cos(toward), math.sin(toward), 0.0)))
    assert d.goals[d.s["goal"]] == 1016 and "goal gate4 done" in logs[-1], logs
    # a section's volume: passed by the unit inside its box (the box of the volume without FOURTH), or by the global its
    # script sets past the wait, and by no rule of the third level's volume of that number
    far = (yard[0] + 40.0, yard[1], yard[2])
    for goal, inside, said, done in ((1016, True, (), True), (1016, False, (37,), True), (1016, False, (), False),
                                     (1018, False, (36,), True), (1018, False, (37,), False), (1017, False, (36,), False),
                                     (1043, False, (24,), False), (1041, False, (24,), True)):
        d, sent, logs = at_goal(goal, yard)
        for sec, tick in ((2.0, 1010), (3.0, 1020)):
            d.sample(sec, tick, world(yard, said, [(goal - drive.FOURTH, yard if inside else far, 1.0)]))
        assert ("goal %d done" % goal in "".join(logs)) == done, (goal, inside, said, logs)
    # the volumes that kill are read up to the level's own count, all of them where the count is not read
    d, sent, logs = driver()
    kill = world(start, (), [(48, far, 2.0), (100, yard, 2.0)])
    kill.update({drive.kill_spec(48): 1, drive.kill_spec(100): 2})
    kill.update((k, 0) for k in drive.KILL_BITS)
    for count, want in ((52, [48]), (132, [48, 100]), (None, [48, 100])):
        d.kills(1000, dict(kill, **{drive.VOLUMES: count}), start)
        assert [n for n, _ in d.s["kill"]] == want, (count, d.s["kill"])
    # rounds in hand for the third level's lift (ARMS_UNDER): with 230 left the unit takes a weapon the level keeps in
    # volume 21's room before the hall and before the last group, not with 260; elsewhere not above arms_under, 200; for
    # volume 46's waves with 290, at its checkpoint
    for goal, rounds, box_at, takes in ((31, (230, 0), (-7.6, -67.0, -13.0), True),
                                        (31, (251, 0), (-7.6, -67.0, -13.0), False),
                                        (31, (150, 40), (-7.6, -67.0, -13.0), True),
                                        ("last", (240, 0), (-41.0, -53.8, -27.0), True),
                                        ("last", (260, 0), (-41.0, -53.8, -27.0), False),
                                        (46, (150, 140), (34.1, -28.25, -4.0), True),
                                        (46, (180, 144), (34.1, -28.25, -4.0), False),
                                        (2, (20, 0), (32.0, -38.9, -6.54), True),
                                        # (down the stair from volume 17's doorway to the rack on the lower floor)
                                        (17, (20, 0), (18.5, -47.1, -5.5), True), (17, (20, 0), (22.8, -41.5, -6.5), True),
                                        (17, (20, 0), (22.8, -41.5, -4.0), False),
                                        (29, (210, 0), (20.2, -79.4, -4.0), False), (29, (60, 20), (20.2, -79.4, -4.0), True)):
        d, sent, logs = driver()
        d.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5), "goal": drive.GOALS.index(goal),
                    "rounds": rounds, "weapon": 5, "vit_now": (30.0, 70.0, 1.0, 1.0), "fallen": []})
        at = d.unframe(box_at) + (box_at[2] + 7.01,)
        if goal == 31:
            # (the run to volume 31 waits for a weapon that is wanted there, not where the unit is under fire)
            box31 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (at[0] - 10.0, at[1], at[2] - 0.5), (1.0,) * 3)
            if takes:
                assert not d.rush(1.0, 1000, at, 31, box31) and "rush" not in d.s, logs
            hit = driver()[0]
            hit.s.update(d.s, hit_at=0 if not takes else 990)
            assert hit.rush(1.0, 1000, at, 31, box31), (rounds, hit.s)
        assert bool(d.take(1000, at, (1.0, 0.0, 0.0))) == takes, (goal, rounds, logs)
        assert ("to the weapons kept" in "".join(logs)) == takes, logs
    # a weapon that fires on with the trigger let go is ended by one pull, once; one whose rounds go down with the
    # trigger's lines, by a change of weapon, or that stand, is not
    for step, pulled, held, pulls in ((3, 900, False, True), (3, 995, False, False), (3, 900, True, False),
                                      (0, 900, False, False), (60, 900, False, False)):
        d, sent, logs = driver()
        d.s.update(pulled_at=pulled, trigger=held, rounds=(240, 0))
        for n in range(1, 6):
            before, d.s["rounds"] = d.s["rounds"], (240 - step * n, 0)
            d.s["prev_tick"] = 1000 + 6 * n
            d.fires_on(1000 + 6 * n, before)
        assert sent == (["+0 press right-trigger 3t"] if pulls else []), (step, pulled, held, sent)
    # an enemy of the yard's waves that stands off higher, or behind a wall, is gone to by a planned way (HUNTS4), from
    # the way's place nearest the unit; one near on its own floor, or a place no way comes near, by a straight walk
    d, sent, logs = driver()
    d.s.update({"fourth": True, "origin": drive.START4, "fa": 0.0})

    def at4(*q):
        return tuple(a + b for a, b in zip(drive.START4, q))
    for foe, unit, first, last in (((25.2, 29.8, -0.42), (22.2, 29.2, -1.46), (22.05, 29.45), (25.25, 30.45)),
                                   ((25.8, 32.6, -0.42), (22.2, 32.6, -0.78), (21.45, 30.65), (25.25, 30.45)),
                                   ((25.2, 29.8, -0.42), (10.4, 15.3, -1.57), (12.85, 20.65), (25.25, 30.45)),
                                   ((9.2, 32.5, 0.14), (10.4, 15.3, -1.57), (9.05, 27.05), (9.25, 32.25)),
                                   ((3.7, 4.0, -0.3), (10.4, 15.3, -1.57), (10.45, 11.45), (6.65, 3.85)),
                                   ((26.93, 37.09, -1.57), (10.4, 15.3, -1.57), (12.25, 24.25), (24.45, 37.85)),
                                   ((19.12, 28.09, -1.62), (12.24, 30.0, -1.56), (12.05, 30.05), (17.25, 29.45)),
                                   ((23.65, 37.24, -1.57), (22.2, 32.65, -1.46), (19.25, 32.05), (23.45, 37.65)),
                                   ((25.8, 32.0, -0.42), (25.2, 30.1, -0.43), None, None),
                                   ((12.0, 20.0, -1.57), (10.4, 15.3, -1.57), None, None)):
        way = d.hunt_way(at4(*foe), at4(*unit))
        assert (way is None) == (first is None), (foe, unit, way)
        if way:
            assert way[d.nearest_point(way, at4(*unit))][:2] == first and way[-1][:2] == last, (foe, unit, way)
    d.s.pop("fourth")
    assert d.hunt_way(at4(25.2, 29.8, -0.42), at4(22.2, 29.2, -1.46)) is None
    # the yard's own weapons: with little left the unit goes to the one on its floor, and to those up the
    # ramp once that one is had; from the start's side of the yard it goes to none
    for unit, went, want in (((13.8, 18.8, -1.57), {}, (6.85, 24.05)), ((10.4, 15.3, -1.57), {}, (6.85, 24.05)),
                             ((10.4, 15.3, -1.57), {(6.85, 24.05, -1.57): 900}, (7.85, 33.85)),
                             ((10.4, 6.0, -1.57), {}, None)):
        d, sent, logs = at_goal("waves4", at4(*unit), origin=drive.START4, fa=0.0, rounds=(0, 0), arms=dict(went))
        way = d.arms(1000, at4(*unit), True)
        assert (way and way[-1][:2]) == want, (unit, went, way)
    # the gate's two strong ones (ARMOURED): with neither in the way to the next place the unit runs by them, not with
    # one in the way or the shield low; one farther off than step_away is not fought
    def by_gate(*foes, shield=1.0):
        d, sent, logs = at_goal(1016, at4(17.0, 17.6, -1.6), fourth=True, origin=drive.START4, fa=0.0,
                                vit_now=(30.0, 70.0, 1.0, shield), team=1, rounds=(40, 0),
                                actors=[(n, 31, 3, at4(*q), 3, 1.0) for n, q in enumerate(foes)])
        return d, logs
    for foes, shield, runs in ((((16.0, 19.0, -1.6), (14.0, 17.0, -1.6)), 1.0, True), (((18.5, 17.8, -1.6),), 1.0, False),
                               (((16.0, 19.0, -1.6),), 0.5, False), ((), 1.0, False)):
        d, logs = by_gate(*foes, shield=shield)
        assert bool(d.rush(1.0, 1000, at4(17.0, 17.6, -1.6), 1016, None)) == runs == ("rush" in d.s), (foes, shield, logs)
    # to volume 52 at a run from 24 off with both weapons dry, with rounds in hand at a walk
    box52 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), at4(19.0, 263.0, -9.0), (3.0, 3.0, 4.0))
    for rounds, x, runs in (((0, 0), 40.0, True), ((60, 0), 40.0, False), ((0, 0), 60.0, False)):
        d, sent, logs = at_goal(1052, at4(x, 257.0, -8.2), origin=drive.START4, fa=0.0, rounds=rounds,
                                vit_now=(30.0, 70.0, 1.0, 1.0))
        assert bool(d.rush(1.0, 1000, at4(x, 257.0, -8.2), 1052, box52)) == runs, (rounds, x, logs)
    # in the third structure with rounds left: a run once it was turned back three times before one goal, not before
    for turned, shield, runs in ((3, 0.8, True), (2, 0.8, False), (3, 0.4, False)):
        d, sent, logs = at_goal(1064, at4(-115.0, 927.0, -17.4), origin=drive.START4, fa=0.0, rounds=(45, 0),
                                vit_now=(30.0, 70.0, 1.0, shield))
        d.s["turned_back"] = {1064: turned}
        assert bool(d.rush(1.0, 1000, at4(-115.0, 927.0, -17.4), 1064, None)) == runs, (turned, shield, logs)
    # on to the gate from the nook under the yard's west walkway, from up on it, and from the yard: each by its own line
    box16 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), at4(30.8, 10.0, -4.0), (8.0, 7.4, 6.0))
    for unit, line in (((12.24, 31.3, -1.56), 1), ((9.6, 32.3, 0.13), 2), ((10.6, 15.0, -1.57), 0)):
        d, sent, logs = at_goal(1016, at4(*unit), origin=drive.START4, fa=0.0, vit_now=(30.0, 70.0, 1.0, 1.0))
        d.approach(1016, box16, at4(*unit), (1.0, 0.0, 0.0), 1000, 1.0)
        assert d.s["hint_line"] == line and "from its point 1 of" in "".join(logs), (unit, d.s.get("hint_line"), logs)
    # from every rack of volume 17's room, a goal behind or two, a line leads on through the doorway and not the wall
    for way in drive.ROWS_17 + drive.ROWS_17S:
        for goal in (41, 40):
            lines = [drive.HINTS[goal]] + [lead for lead, j in drive.LEADS[goal]]
            line = min(lines, key=lambda l: min(math.dist(q[:2], way[-1][:2]) for q in l))
            assert min(math.dist(q[:2], way[-1][:2]) for q in line) < (1.0 if goal == 40 else 4.0), (goal, way[-1])
            assert goal == 41 or drive.DOOR_17[0] in line, (goal, way[-1])
    # every kept weapon's way ends in reach of its box or in it, on a floor of its own height
    for goal, known in drive.ARMS.items():
        assert goal in drive.GOALS + drive.GOALS4 + drive.GOALS5 + drive.GOALS6 + drive.GOALS7, goal
        for way, (x0, x1, y0, y1) in known:
            assert x0 < x1 and y0 < y1 and all(len(q) == 3 for q in way), (goal, way)
            far = 20.0 if goal in (17, 41, 40) else 6.5     # (back through the doorway from the two rooms after it)
            assert x0 - far <= way[-1][0] <= x1 + far and y0 - far <= way[-1][1] <= y1 + far, (goal, way)


class ToyRide:
    """A made-up vehicle for drive.py, with no game: a unit on an open floor with a script followed as ToyAim's is, and a
    pool of objects with a vehicle in it, which the action button, held beside it, takes the unit into. There the look
    stick turns the view (at a share of the speed on foot), the vehicle turns to the view, and the move stick drives it.
    A wall may stand across its way, and another vehicle (kind, place) that somebody drives. A thing it rides up on
    (rock, a place and how near) tips it while the stick pushes it on, and it comes back once that is let go."""

    fps, KIND, TAGS = 30.0, 2, 0x100000                 # the vehicle's kind; a table's place
    # the seats, by the game's own test: the marker in the vehicle's frame, its way and side, the unit's side, in degrees
    SEATS = {0: (((0.07, 0.26), 80.0, 70.0, 70.0),), 2: (((0.18, 0.0), 180.0, 110.0, 60.0),)}
    SEATS5 = {0: (((-0.03, 0.18), 90.0, 80.0, 70.0), ((-0.03, -0.18), -90.0, 80.0, 70.0))}     # (the fifth level's: two doors)

    def __init__(self, drive, unit, vehicle, goal=1053, wall=None, share=0.6, taken=False, opts=(),
                 other=None, rock=None, flags=(0, 0)):
        self.rock, self.up, self.least, self.flags = rock, 1.0, 1.0, flags
        self.other, self.place_no = other, 0                    # (which of the vehicle's seats the button takes)
        self.d, self.t, self.tick, self.wait, self.made, self.steps, self.logs = drive, 10.0, 5000.0, [], 0, [], []
        self.pos, self.yaw, self.pitch = list(unit), 90.0, 0.0
        self.at, self.head, self.speed, self.wall, self.share = list(vehicle), -100.0, 0.0, wall, share
        self.seat, self.taken, self.feet, self.stick, self.trigger, self.hold = None, taken, (0, 0), (0, 0), False, None
        self.boxes, self.fired, self.spot = [], 0, True         # (spot: whether it turns while it stands)
        self.driver = dr = drive.Driver(self.send, lambda: "", self.logs.append, [], drive.parse_opts(list(opts)))
        dr.memory, dr.s["lvl"], dr.s["play"] = self.memory, 0.5, 1.0
        dr.begin4(1.0, 4990, self.pos, goal, "a check")
        dr.s["passed"] = [(g, 900) for g, _ in dr.s["passed"]]
        self.look = drive.Look(ToyAim.CURVE, ToyAim.THRESHOLD, ToyAim.RAMPS, ToyAim.SPEED)
        drive.Look.read = classmethod(lambda cls, reads: self.look)
        self.fifth = goal >= drive.FIFTH
        if self.fifth:
            self.KIND = 0

    def send(self, lines):
        self.wait.extend(lines)

    def by_seat(self):
        """Whether the game would take the unit in from where it stands and looks."""
        h = math.radians(self.head)
        for (ahead, left), way, side, sight in (self.SEATS5 if self.fifth else self.SEATS)[self.KIND]:
            mark = (self.at[0] + ahead * math.cos(h) - left * math.sin(h), self.at[1] + ahead * math.sin(h) + left * math.cos(h))
            to = math.degrees(math.atan2(mark[1] - self.pos[1], mark[0] - self.pos[0]))
            if math.dist(self.pos, (*mark, self.at[2])) <= (1.75 if self.fifth else 1.25) and \
                    abs((to - self.yaw + 180.0) % 360.0 - 180.0) <= sight and \
                    abs((to + 180.0 - self.head - way + 180.0) % 360.0 - 180.0) <= side:
                return True
        return False

    def memory(self, address, size):
        """The pool at 0x1000 with the unit at 5 and the vehicle at 9, the types at TAGS, the objects from 0x200000."""
        heads = bytearray(12 * self.d.POOL_SIZE)
        struct.pack_into("<HBBII", heads, 60, 0x77, 1, 0, 0, 0x200000)
        struct.pack_into("<HBBII", heads, 108, 0x99, 1, 1, 0, 0x201000)
        none = 0xffffffff
        unit, car, big = bytearray(0x400), bytearray(0x400), bytearray(0x400)
        if self.other:
            struct.pack_into("<HBBII", heads, 144, 0xaa, 1, 1, 0, 0x202000)
            struct.pack_into("<IIIIIII", big, 0, 0xe0000 + self.other[0], 0, 0, none, none, none, 0)
            struct.pack_into("<12f", big, 0x64, *self.other[1], 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0)
        struct.pack_into("<IIIII", unit, 0, 0xabc, 0, 0, none, none)
        struct.pack_into("<h", unit, 0x1fc, 0 if self.seat or self.taken else -1)
        struct.pack_into("<IIIII", car, 0, 0xe0000 + self.KIND, 0, 0, none,
                         0x770005 if self.seat or self.taken else none)
        struct.pack_into("<I", car, 0x14, none)
        h = math.radians(self.head)
        struct.pack_into("<12f", car, 0x64, *self.at, math.cos(h), math.sin(h), 0.0, 0.0, 0.0, self.up,
                         self.speed * math.cos(h), self.speed * math.sin(h), 0.0)
        struct.pack_into("<H", car, 0x10a, self.flags[0])
        struct.pack_into("<I", car, 0x134, self.flags[1])
        types = b"".join(struct.pack("<II", 0, 0xe0000 + k) + bytes(0x20) for k in range(8))
        for base, data in ((0x1000, heads), (self.TAGS, types), (0x200000, unit), (0x201000, car),
                           (0x202000, big)):
            if base <= address and address + size <= base + len(data):
                return bytes(data[address - base:address - base + size])
        return None

    def reads(self):
        d, y, p, h = self.d, math.radians(self.yaw), math.radians(self.pitch), math.radians(self.head)
        r = {d.VOLUMES: d.VOLUMES5 if self.fifth else d.VOLUMES4,
             d.PLACE: struct.pack("<3f", *(self.pos if not self.seat else (0.0, 0.0, 0.3))),
             d.FACING: struct.pack("<3f", math.cos(y) * math.cos(p), math.sin(y) * math.cos(p), math.sin(p)),
             d.VITALITY: struct.pack("<4f", 30.0, 70.0, 1.0, 1.0), d.LOOK_VIEW: struct.pack("<2f", y, p),
             d.POOL: 0x1000, d.VEHICLE_TYPES: self.TAGS, d.RIDE: 0x990009 if self.seat else 0xffffffff,
             d.RIDE_SEAT: self.place_no if self.seat else 0xffff}
        if self.seat:
            r.update(zip(d.RIDE_READS[2:], (struct.pack("<3f", *v) for v in (
                self.at, (math.cos(h), math.sin(h), 0.0), (0.0, 0.0, self.up),
                (self.speed * math.cos(h), self.speed * math.sin(h), 0.0)))))
        for n, place, half in self.boxes:
            for field, v in zip(d.BOX_FIELDS, ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), tuple(c - half for c in place),
                                               (2 * half,) * 3)):
                r[d.box_spec(n, field)] = struct.pack("<3f", *v)
        return r

    def run(self, seconds, until=None):
        d, dt, end, sample, read = self.d, 1.0 / 30.0, self.t + seconds, self.t, self.t
        while self.t < end:
            self.t, self.tick = self.t + dt, self.tick + 1.0
            if self.t >= read:
                read = self.t + 0.05
                ToyAim.lines(self, self.t)
            for step in sorted(self.steps):
                if step[0] > self.t or step not in self.steps:
                    continue
                self.steps.remove(step)
                w = step[2]
                if w[0] == "drop":
                    self.steps = [q for q in self.steps if q[1] > step[1]]
                elif w[:2] == ["stick", "right"]:
                    self.stick = (float(w[2]), float(w[3]))
                elif w[:2] == ["stick", "left"]:
                    self.feet = (float(w[2]), float(w[3]))
                elif w[1] == "right-trigger":
                    self.trigger = w[0] == "down"
                elif w[1] == "x-button":
                    self.hold = self.tick + int(w[2][:-1])
            for k, v in enumerate(ToyAim.stretched(d, *self.stick)):
                turn = self.look.turn(k, v, dt, 0.0) * (1.0 if v > 0 else -1.0) * (self.share if self.seat else 1.0)
                if k == 0:
                    self.yaw -= turn
                else:
                    self.pitch = max(-85.0, min(85.0, self.pitch + turn))
            y = math.radians(self.yaw)
            if self.hold and self.tick >= self.hold - 10:           # (held long enough: into the seat, or out of it)
                self.hold = None
                if self.seat:
                    self.seat, self.pos = None, [self.at[0] + 1.2, self.at[1], self.at[2]]
                elif self.up < 0.6:                                 # (on its side: turned back up from near by)
                    self.up = 1.0 if math.dist(self.pos, self.at) < 1.3 else self.up
                elif self.by_seat() and not self.taken and self.flags == (0, 0):
                    self.seat = 1
            if self.seat:
                off = (self.yaw - self.head + 180.0) % 360.0 - 180.0
                self.head += max(-4.0, min(4.0, off)) * (1.0 if self.spot else min(1.0, abs(self.speed) / 0.1))
                self.speed += max(-0.01, min(0.01, 0.25 * self.feet[1] - self.speed))
                h = math.radians(self.head)
                to = (self.at[0] + self.speed * math.cos(h), self.at[1] + self.speed * math.sin(h))
                on = self.rock and math.dist(to, self.rock[0]) < self.rock[1] and self.feet[1] > 0.0 and \
                    math.dist(to, self.rock[0]) < math.dist(self.at[:2], self.rock[0])
                self.up = max(-1.0, self.up - 0.04) if on else min(1.0, self.up + 0.03)
                self.least = min(self.least, self.up)
                if self.up <= 0.0:                                  # (over on its side: the game puts the unit out)
                    self.seat, self.pos = None, [self.at[0] + 1.2, self.at[1], self.at[2]]
                if self.wall and self.wall(to) or on:
                    self.speed = 0.0
                else:
                    self.at[:2] = to
                    q = [a - b for a, b in zip(self.at, d.START4)]
                    self.at[2] = d.START4[2] + min(d.ROAD5 if self.fifth else d.ROAD4,
                                                   key=lambda r: d.dxy(r, q) + abs(r[2] - q[2]))[2]
                self.fired += self.trigger
            else:
                self.pos[0] += d.SPEED * (self.feet[1] * math.cos(y) + self.feet[0] * math.sin(y))
                self.pos[1] += d.SPEED * (self.feet[1] * math.sin(y) - self.feet[0] * math.cos(y))
            if self.t >= sample:
                sample = self.t + 0.2
                self.driver.sample(self.t, int(self.tick), self.reads())
            if until and until(self):
                return True
        return until is None


@check
def driver_vehicle_tips():
    """The ridden vehicle's stick is let go as it tips over: at a thing it rides up on it comes back and goes
    round, where without the rule it turns over; on a slope that holds it at a slant it is driven on; and the lips that
    threw it up in a run are come to at half the stick."""
    drive = load_drive()
    look_read, tip_, lost_ = drive.Look.read, drive.TIP, drive.TIP_LOST
    o, road = drive.START4, drive.ROAD4
    try:
        n = min(range(len(road)), key=lambda k: drive.dxy(road[k], (7.0, 272.7)))
        a_, b_ = ([c + e for c, e in zip(o, road[k])] for k in (n, n + 1))
        rock_ = ((a_[0] + 0.45 * (b_[0] - a_[0]) + 0.5, a_[1] + 0.45 * (b_[1] - a_[1])), 1.7)
        ends = []
        for on in (True, False):
            drive.TIP, drive.TIP_LOST = (tip_, lost_) if on else (-9.0, -9.0)
            w = ToyRide(drive, a_, a_, goal=1053, rock=rock_)
            w.seat = 1
            w.run(60.0, lambda w: not w.seat or drive.dxy(w.at, b_) < 3.0)
            ends.append((bool(w.seat), w.least, "\n".join(w.logs)))
        assert ends[0][0] and ends[0][1] > 0.0 and "the vehicle tips" in ends[0][2], ends[0]
        assert not ends[1][0] and ends[1][1] <= 0.0 and "the vehicle tips" not in ends[1][2], ends[1]
        # the rule by itself, over samples (ticks since the last one, the upward axis) as the traces had them
        drive.TIP, drive.TIP_LOST = tip_, lost_
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)

        def over(samples, stick=1.0, speed=4.5):
            r, tick, got = {}, 5000, []
            for ticks, up in samples:
                tick += ticks
                got.append(d.tips(r, tick, up, (0.0, stick), speed))
            return got, r, tick
        # a run over the lip: from 0.93 to 0.01 between two samples, then upright again
        assert over(((11, 0.98), (10, 0.93), (13, 0.01), (10, -0.58), (12, -0.99), (12, 0.40), (13, 0.98)))[0] == \
            [False, False, True, True, True, True, False]
        # a run rides up on something it was backed into: let go at the first of them, and then ahead, not back again
        got, r, tick = over(((8, 0.97), (6, 0.84), (6, 0.61), (6, 0.52), (6, 0.58), (6, 0.90)), -1.0, 0.3)
        assert got == [False, False, True, True, False, False] and r["back"] == -1, (got, r)
        got, r, tick = over(((8, 0.97), (6, 0.84), (6, 0.61), (6, 0.52), (6, 0.58)), 1.0, 0.3)
        assert got[-1] is False and r["back"] == tick + 30, (got, r)            # (and one it drove up on: back from it)
        # a run along the slope at a slant: held for a moment, never for good
        slope = over([(6, 0.98), (4, 0.94), (4, 0.61), (2, 0.55), (4, 0.58), (5, 0.54), (4, 0.53)] + [(8, 0.60), (6, 0.58)] * 12)[0]
        assert sum(slope) <= 3 and not any(slope[7:]), slope
        # a slant that neither falls nor rises is driven on after TIP_LONG ticks
        flat = over([(6, 0.9), (6, 0.6)] + [(6, 0.6)] * 20)[0]
        assert 4 <= sum(flat) <= drive.TIP_LONG // 6 + 1 and not any(flat[-10:]), flat
        # over a lip: the stick is half ahead before it, whole again behind it, and the samples come at a fight's pace
        k = min(range(len(road)), key=lambda k: drive.dxy(road[k], (-35.0, 802.7)))
        w = ToyRide(drive, *([[c + e for c, e in zip(o, road[k - 1])]] * 2), goal=1062)
        w.seat, seen = 1, []
        while w.t < 60.0 and drive.dxy(w.driver.frame(w.at), road[k + 1]) > 3.0:
            w.run(0.2)
            seen.append((w.driver.frame(w.at)[:2], w.feet[1], w.driver.s.get("tilt_at", 0) > w.tick - 31))
        x, y, far = min(drive.SLOW4, key=lambda q: math.dist(q[:2], (-34.6, 802.4)))
        inside_ = [q for q in seen if math.dist(q[0], (x, y)) < far - 2.0]       # (samples are up to 1.7 apart)
        assert inside_ and all(abs(q[1] - drive.SLOW_STICK) < 0.01 and q[2] for q in inside_), inside_
        assert seen[-1][1] == 1.0, seen[-3:]
        for x, y, far in drive.SLOW4:
            assert min(drive.off_line(a, b, (x, y))[0] for a, b in zip(road, road[1:])) < 1.5, (x, y)
    finally:
        drive.Look.read, drive.TIP, drive.TIP_LOST = look_read, tip_, lost_


@check
def driver_sixth_level():
    """The level after that: the A button through its two opening scenes and its play begun at its start; its known
    ways joined end to end; its waits at the lock, for the lift and on it; and the curb of the fifth level's ledge."""
    drive = load_drive()
    goals = [g for g in drive.GOALS6 if isinstance(g, int)]
    assert drive.GOALS6[-1] == "end6" and len(set(drive.GOALS6)) == len(drive.GOALS6)
    assert not set(goals) & set(drive.GOALS + drive.GOALS4 + drive.GOALS5)
    assert all(0 <= g - drive.SIXTH < drive.VOLUMES6 and drive.DWELL[g] == 5 for g in goals)
    last = None
    for g in drive.GOALS6:
        way = drive.HINTS.get(g)
        if way is None:
            assert g in ("arena6", "fly6", "end6"), g
            last = drive.FLY6[-1] if g == "fly6" else last
            continue
        assert last is None or min(drive.dxy(last, q) for q in way) < 5.5, (g, last, way)
        for a, b in zip(way, way[1:]):
            long, up = drive.dxy(a, b), b[2] - a[2]
            assert 0.2 < long < 15.0 and (abs(up) < 0.45 * long + 0.2 or -2.5 < up < 0.0 and long < 1.0 or len(b) == 4 and 0.5 < up < 1.0), (g, a, b)
        last = way[-1]
    at6 = lambda x, y, z: struct.pack("<3f", x, y, z)

    def world(place, count=drive.VOLUMES6):
        return {drive.VOLUMES: count, drive.PLACE: at6(*place), drive.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)}
    for from_fifth in (True, False):
        logs, sent = [], []
        d = drive.Driver(sent.extend, lambda: "", logs.append, opts=None if from_fifth else drive.parse_opts(["resume=3003"]))
        d.s["lvl"] = 1.0
        sec = 5000.0
        if from_fifth:
            d.begin4(1.0, 50000, (490.0, 1.7, -7.5), 2066, "a check")
            d.s.update(goal=len(drive.GOALS5) - 1, passed=[("aboard5", 49490)])
            d.sample(sec, 49500, world((476.0, -34.0, -5.6), drive.VOLUMES5))
        for tick in range(0, 1000, 60):                 # (a scene, the unit 160 away)
            sec += 2.0
            d.sample(sec, tick, world((-23.7, -0.4, -56.2)))
            assert not d.s.get("sixth"), logs
        assert 5 <= sum("a-button" in l for l in sent) <= 7, sent
        for tick in (7, 12, 40):
            sec += 2.0
            d.sample(sec, tick, world((121.87, -1.94, 75.0)))
        assert d.s.get("sixth") and not d.s["fifth"] and d.goals[d.s["goal"]] == 3003 and "the sixth level's play begins" in "\n".join(logs), logs
        assert not d.board(4000, {}, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and not d.fetch(4000, {}, (0.0, 0.0, 0.0))
    # whom it fights: team 3 are its friends there, and enemies in every level before
    d.s["team"] = 1
    assert [d.enemy(t_) for t_ in (1, 2, 3, 6)] == [False, True, False, True]
    d.s["sixth"] = False
    assert [d.enemy(t_) for t_ in (1, 2, 3, 6)] == [False, False, True, True]
    d.s["sixth"] = True
    # the blade it begins with: known by four pulls that spend nothing, and changed for the other weapon; not one that does
    for spends, blade in ((0.0, True), (0.01, False)):
        db = drive.Driver([].extend, lambda: "", lambda text: None)
        pressed, spent = [], 0.0
        db.send = pressed.extend
        db.s.update(energy=True, rounds=(100, 90), pulls=0, sixth=True)
        for i in range(14):
            db.s.update(weapon=0x30001, pulls=i)
            db.blade(20 * i, {drive.HELD: 0, drive.weapon_specs(0)[2]: struct.pack("<f", spends * i)})
        assert (pressed == ["+0 press y-button 4t"] * 2) == blade and bool(db.s.get("blades")) == blade, (spends, pressed)
        assert blade or not pressed, pressed
        # (the other one in hand then, too hot to fire: kept)
        for i in range(14, 24):
            db.s.update(weapon=0x40002, pulls=i)
            db.blade(20 * i, {drive.HELD: 1, drive.weapon_specs(1)[2]: struct.pack("<f", 0.4)})
        assert len(pressed) == 2 * blade and 0x40002 not in db.s.get("blades", ()), (spends, pressed)
    # (the one taken up on the seventh level: by its kind at once, and kept in hand where a part is cut)
    db = drive.Driver([].extend, lambda: "", lambda text: None)
    db.send = (pressed := []).extend
    db.s.update(energy=True, rounds=(100, 24), pulls=0, sixth=True, seventh=True, weapon=0x50003, cutting=195)
    kind_ = {drive.HELD: 1, drive.weapon_specs(1)[2]: struct.pack("<f", 0.3), drive.BLADE_TYPE: 0xe0010004, drive.magazine_specs(1)[0]: 0xe0010004}
    db.blade(200, kind_)
    assert db.s["blades"] == [0x50003] and not pressed
    db.blade(300, kind_)
    assert pressed == ["+0 press y-button 4t"]
    both_ = {drive.HELD: 0}
    for i, handle in enumerate((0x30001, 0x40002)):
        both_.update(zip(drive.weapon_specs(i), (handle, 0, struct.pack("<f", 0.1 * i))))
        both_.update(zip(drive.magazine_specs(i), (7 + i, 0, 0)))
    assert drive.rounds(both_) == (100, 90) and drive.rounds(both_, 0x30001) == (0, 90) and drive.rounds(both_, 0x40002) == (100, 0)
    # a fight's side steps on its narrow floors: along them, not over their edges; free elsewhere
    north, east = math.pi / 2, 0.0
    for place, way, ok_ in (((125.0, 6.0, 69.4), north, False), ((125.0, 6.0, 69.4), -north, False), ((125.0, 6.0, 69.4), east, True),
                            ((125.0, 5.4, 69.4), north, True) , ((140.3, 3.0, 64.5), east, False), ((140.3, 3.0, 64.5), north, True),
                            ((138.0, 1.2, 64.0), -north, False), ((138.0, 1.2, 64.0), east, True), ((130.0, 1.0, 64.5), north, True)):
        assert d.footing(place, way, 0.8) == ok_, (place, way)
    # its waits, each on what the game's devices read
    stood, passed, rested = [], [], []
    d.stand_at = lambda goal, place, *_: stood.append((goal, place))
    d.passed = lambda seconds, tick, pos, note: passed.append(note)
    d.rest = lambda *_: rested.append(1)
    d.s.update(passed=[(3003, 100)], ex={"structure": 0}, dev={}, vit_now=(1, 1, 1.0, 1.0))
    wait = lambda goal, pos, tick=200: d.rooms6(1.0, tick, pos, goal, (1.0, 0.0, 0.0))
    assert wait("door6", (96.0, 0.0, 70.0)) and stood.pop()[0] == "door6" and not passed
    d.s["dev"][228] = 1.0
    assert wait("door6", (96.0, 0.0, 70.0)) and passed.pop() and not stood
    d.s["dev"][229] = 1.0
    assert wait("lock6", (100.3, 0.5, 70.0)) and stood.pop()[0] == "lock6" and not passed      # (the structure is still 0)
    d.s["ex"]["structure"] = 3
    assert wait("lock6", (100.3, 0.5, 70.0)) and passed.pop() and not stood
    d.s["passed"] = [(3014, 250)]
    for tick, place, up in ((300, 0.3, False), (400, 0.1, False), (440, 0.0, False), (460, 0.0, True)):
        d.s["dev"][222] = place
        assert wait("lift6", (126.3, 0.1, 64.5), tick) and bool(passed) == up and bool(stood) != up, (tick, place)
        del stood[:]
    del passed[:]
    assert wait("west6", (124.0, -3.0, 64.5), 480) and stood.pop()[0] == "west6" and not passed
    assert wait("west6", (121.3, 0.3, 64.5), 490) and passed.pop() and not stood
    d.s["passed"], pressed = [(3016, 600)], []
    d.send = pressed.extend
    assert wait("ride6", (124.0, 0.0, 64.9), 700) and stood.pop()[0] == "ride6" and not pressed     # (onto its middle first)
    look, looks = d.look_to, []         # (its control is looked at before each press, as the great machine's below)
    d.look_to = lambda place, *_: looks.append(place) or len(looks) < 3
    assert wait("ride6", (122.9, 0.1, 64.5), 690) and wait("ride6", (122.9, 0.1, 64.5), 692) and not pressed
    assert looks == [drive.LIFT_CONTROL6] * 2
    for tick, place, n_ in ((700, 0.0, 1), (750, 0.0, 1), (795, 0.0, 2), (900, 0.2, 2), (1200, 0.9, 2)):
        d.s["dev"][222] = place
        assert wait("ride6", (122.9, 0.1, 64.9 - 22 * place), tick) and not passed
        assert sum("x-button" in l for l in pressed) == n_, (tick, pressed)
    assert wait("ride6", (122.9, 0.0, 42.7), 1300) and passed.pop() and not wait(3010, (112.0, 0.0, 70.0))
    d.look_to = look
    # the room below: the great machine's control first, from beside it, once in 120 ticks while the machine is at 0
    del pressed[:]
    d.s["passed"], d.s["dev"][242] = [(3025, 1400)], 0.0
    assert wait("panel6", (131.0, -2.7, 40.0), 1500) and stood.pop()[0] == "panel6" and not pressed
    look, looks = d.look_to, []
    d.look_to = lambda place, *_: looks.append(place) or len(looks) < 3
    assert wait("panel6", (147.7, 5.9, 40.8), 1590) and wait("panel6", (147.7, 5.9, 40.8), 1592) and not pressed
    assert looks == [drive.CONTROL6] * 2
    for goal in ("panel6", "arena6"):
        for tick, n_ in ((1600, 1), (1650, 1), (1730, 2)):
            assert wait(goal, (147.7, 5.9, 40.8), tick) and not passed
            assert sum("x-button" in l for l in pressed) == n_, (tick, pressed)
        pressed.clear()
        del d.s["pressed6"]
    d.s["dev"][242], d.look_to = 0.3, look
    assert wait("panel6", (147.7, 5.9, 40.8), 1800) and passed.pop() and not stood
    # (an enemy that flies 10 over it, or stands in an opening of its side, is not gone to)
    d.s.update(actors=[], hunts={})
    went, d.approach = [], lambda *a, **k: went.append(a[0])
    for at, ok_ in (((136.0, 0.0, 54.7), False), ((140.0, 10.9, 40.0), False), ((140.0, 4.0, 42.0), True)):
        d.s["actors"] = [(0, 44, 5, at, 0, 0, 0, 0)]
        assert d.hunt(1.0, 1900, (147.7, 5.9, 40.8), (1.0, 0.0, 0.0), 30.0) == ok_ == bool(went), at
    d.s["actors"] = []
    d.s.pop("hunted")
    # (one on the ring round it is gone to by the ramp on its own side; one below, or from the ring, straight)
    for p, pos, end in (((136.8, 8.7, 42.3), (136.6, 6.5, 40.0), (138.9, 8.3)), ((131.0, -7.0, 42.3), (140.0, 3.5, 40.0), (131.5, -6.1)),
                        ((140.0, 4.0, 40.0), (136.6, 6.5, 40.0), None), ((131.0, -7.0, 42.3), (138.9, -8.3, 42.3), None)):
        way = d.hunt_way(p, pos)
        assert (way and way[-1][:2]) == end and (way is None or min(q[2] for q in way) < 39.3), (p, pos, way)
    # and hunted through with a full shield, stood in with less, until its door is open
    hunts, d.hunt = [], lambda *a: hunts.append(1) or True
    del rested[:]
    assert wait("arena6", (132.0, -4.0, 40.0), 2000) and len(hunts) == 1 and not rested
    d.s["vit_now"] = (1, 1, 1.0, 0.5)
    assert wait("arena6", (132.0, -4.0, 40.0), 2010) and len(hunts) == 1 and rested
    d.s["dev"][238] = 1.0
    assert not passed and wait("arena6", (132.0, -4.0, 40.0), 2020) and passed.pop()
    # the last room's gallery: each door is gone to in its turn, and through the one that opens
    went, d.approach = [], lambda goal, box, *a, **k: went.append(box[3][1] + 0.4)
    d.s.update(passed=[(3071, 5000)], hall6=None)
    del rested[:]
    for tick, pos, doors, y in ((5010, (127.0, 0.0, 26.5), (0.0, 0.0), 6.4), (5600, (122.5, 6.4, 28.0), (0.0, 0.0), None),
                                (6210, (122.5, 6.4, 28.0), (0.0, 0.0), -6.4), (6500, (122.5, -6.4, 28.0), (0.0, 0.0), None),
                                (6510, (122.5, -6.4, 28.0), (1.0, 0.0), -8.5), (7500, (122.5, -6.8, 28.0), (0.0, 0.0), -8.5)):
        d.s["dev"].update({215: doors[0], 221: doors[1]})
        assert wait("halls6", pos, tick) and not passed
        assert (round(went.pop(), 2) == y if y else rested.pop()) and not went and not rested, (tick, pos)
    assert wait("halls6", (122.6, -8.2, 28.0), 7600) and "south" in passed.pop()
    # the flight: from the last room's seat place by place to the landing, the seat left there; then the siege until global 27
    turns, clear = [0.0, 0.0], []
    d.look, look = type("L", (), {"push": lambda self, x, y, *_: turns.__setitem__(slice(None), [x, y]) or ((0, 0), 1.0),
                                  "stick": lambda self, x, y: (x, y)})(), d.look
    d.look_held, d.running_pace, d.send = 0.0, lambda: 30.0, pressed.extend
    d.passed = lambda seconds, tick, pos, note: passed.append(note) or d.s.update(goal=d.s["goal"] + 1)
    d.s["globals"], tick = {27: 0}, 10000
    for trip, end, high in (("a dip", drive.PEEK6[-1], (26.5, 28.6)), ("the landing", drive.FLY6[-1], (54.4, 57.0))):
        pos, yaw, pitch, out, seen = (115.5, 3.0, 27.2), 180.0, 0.0, None, []
        d.s.update(goal=drive.GOALS6.index("board6"), view=(yaw, pitch), fw_seen=(-1.0, 0.0, 0.0))
        assert d.by_road(pos) and d.peeked() == (trip != "a dip")
        del pressed[:]
        for k in range(1400):
            tick += 4
            d.s.update(prev_tick=tick, seat={"seat": 0, "handle": 7, "place": pos})
            assert d.fly(1.0, tick, pos) and (k or passed.pop())
            if any("x-button" in l for l in pressed):
                out = pos
                break
            ahead = [float(l.split()[-1]) for l in pressed if "stick left" in l][:1] or [0.0]
            yaw, pitch, turns[:] = yaw + max(-9.0, min(9.0, turns[0])), pitch + max(-6.0, min(6.0, turns[1])), [0.0, 0.0]
            d.s["view"] = (yaw, pitch)
            h, v = math.radians(yaw), math.radians(pitch)
            pos = tuple(a + 0.7 * ahead[0] * b for a, b in zip(pos, (math.cos(h) * math.cos(v), math.sin(h) * math.cos(v), math.sin(v))))
            seen.append(pos)
            del pressed[:]
        assert out and drive.dxy(out, end) < 3.1 and high[0] < out[2] < high[1], (trip, out, k)
        assert all(q[2] < 51.0 for q in seen if q[0] > 65.0 and abs(q[1]) < 20.0)   # (under the box that kills over the way out)
        assert max(q[1] for q in seen) > 100.5
        if trip == "a dip":
            d.s.update(seat=None, goal=drive.GOALS6.index("board6"))
            assert not d.fly(1.0, tick + 4, pos) and d.peeked() and not d.by_road(pos)      # (and no vehicle until global 27)
            d.s["globals"][27] = 1
    d.s.update(seat=None)
    assert not d.fly(1.0, tick + 4, out) and "fly" not in d.s
    assert wait("fly6", (7.0, 139.0, 53.9), 13010) and passed.pop() == "on the landing"
    d.s["vit_now"] = (1, 1, 1.0, 0.5)
    d.s["globals"][27] = 0
    assert wait("siege6", (7.0, 139.0, 53.9), 13020) and stood.pop()[0] == "siege6" and not passed
    d.s["globals"][27] = 1
    assert wait("siege6", (7.0, 139.0, 53.9), 13030) and "27" in passed.pop()
    d.s["goal"] = drive.GOALS6.index("fly6")                    # (out of the seat in the room it began from: to a vehicle again)
    assert wait("fly6", (114.0, 2.0, 26.5), 13040) and d.goals[d.s["goal"]] == "board6"
    # the ledge before the fifth level's platform: off its east curb first, and on by the known way from there
    d = drive.Driver([].extend, lambda: "", lambda text: None)
    d.begin4(1.0, 40000, (485.0, 11.0, -5.6), "aboard5", "a check")
    walked, pushes = [], []
    d.approach = lambda *a, **k: walked.append(a[0])
    at = lambda x, y: tuple(d.unframe((x, y))) + (-5.6,)
    push, d.push = d.push, lambda pos, fw, target, ticks, tick, why, **k: pushes.append((why, d.frame(target)[0])) or push(
        pos, fw, target, ticks, tick, why, **k)
    d.stand_at("aboard5", drive.LEDGE5, 1.0, 40228, at(1077.59, 641.16), (1.0, 0.0, 0.0))
    assert [w for w, _ in pushes] == ["curb"] and pushes[0][1] < 1077.1 and not walked, pushes
    d.stand_at("aboard5", drive.LEDGE5, 1.0, 40232, at(1077.55, 641.16), (1.0, 0.0, 0.0))
    assert len(pushes) == 1 and not walked
    d.stand_at("aboard5", drive.LEDGE5, 1.0, 40240, at(1077.2, 641.16), (1.0, 0.0, 0.0))
    assert walked == ["aboard5"] and "pending" not in d.s


@check
def driver_seventh_level():
    """The level after the sixth: its play begun where its opening scene puts the unit, from the sixth level's end
    and from the level list; its known ways; its two waits; and what of the sixth level's own rules must not reach into it."""
    drive = load_drive()
    goals = [g for g in drive.GOALS7 if isinstance(g, int)]
    assert drive.GOALS7[-1] == "end7" and not set(drive.GOALS7) & set(drive.GOALS + drive.GOALS4 + drive.GOALS5 + drive.GOALS6)
    assert all(0 <= g - drive.SEVENTH < drive.VOLUMES7 and drive.DWELL[g] == 5 for g in goals)
    # (from the bridge at the shaft's foot, where the game saves, every way goes through the door at its end, y 82.2, first)
    for g in (4018, 4019, 4020):
        way = drive.HINTS[g]
        k = min(range(len(way)), key=lambda i: math.dist(way[i][:2], (-4.2, 82.3)))
        assert abs(way[k][1] - 82.1) < 0.3 and way[k][0] > -7.9 and any(q[0] < -8.5 and abs(q[1] - 82.1) < 0.3 for q in way[k:]), (g, way)
    last = (1.08, 136.01, 53.9 - drive.START6[2])
    bare = {"cut7", "down7", "scene7", "fly7", "land7", "boss7"}       # (no way of their own: a place's, a flight, a scene)
    for g in drive.GOALS7[:-1]:
        if g in bare:
            assert g not in drive.HINTS, g
            continue
        way = drive.HINTS[g]
        # (a lift, a scene, a drop and a flight come before those)
        assert g in (4018, 4035, "core8", 4050, 4057) or min(math.dist(last[:3], q[:3]) for q in way) < 4.0, (g, last, way)
        for a, b in zip(way, way[1:]):
            # (the way down in the core goes over its ramps' sides)
            assert 0.2 < drive.dxy(a, b) < 9.0 and (-3.0 if g == "core8" else -2.5) < b[2] - a[2] < 0.05 + 0.5 * drive.dxy(a, b), (g, a, b)
        last = way[-1]
    at = lambda place, count: {drive.VOLUMES: count, drive.PLACE: struct.pack("<3f", *place), drive.FACING: struct.pack("<3f", 0.0, -1.0, 0.0)}
    for from_sixth in (True, False):
        logs, sent = [], []
        d = drive.Driver(sent.extend, lambda: "", logs.append, opts=None if from_sixth else drive.parse_opts(["resume=4013"]))
        d.s["lvl"], sec = 1.0, 6000.0
        if from_sixth:
            d.begin4(1.0, 50000, (121.87, -1.94, 75.0), 3003, "a check")
            d.s.update(goal=len(drive.GOALS6) - 1, passed=[(3121, 75922)])
            d.sample(sec, 75933, at((1.61, 138.9, 53.91), drive.VOLUMES6))
        for tick in (0, 60, 727, 2):                                        # (the opening scene, the unit 7.3 away)
            sec += 2.0
            d.sample(sec, tick, at((5.69, 130.24, 53.91), drive.VOLUMES7))
            assert not d.s.get("seventh"), logs
        for tick in (5, 30, 60):
            sec += 2.0
            d.sample(sec, tick, at((1.08, 136.01, 53.91), drive.VOLUMES7))
        assert d.s.get("seventh") and d.s["sixth"] and not d.s["fifth"] and d.goals[d.s["goal"]] == 4013, logs
        assert "the seventh level's play begins" in "\n".join(logs), logs
    d.s["team"] = 1
    assert [d.enemy(t_) for t_ in (1, 2, 3, 6, 7)] == [False, True, False, True, False]
    assert d.rides() == {} == d.rides(every=True)
    assert d.footing((125.0, 6.0, 69.4), math.pi / 2, 0.8) and d.hunt_way((130.0, 8.3, 40.7), (130.0, 0.3, 38.7)) is None
    stood, passed, rested, pushed = [], [], [], []
    d.stand_at = lambda goal, place, *_: stood.append((goal, place))
    d.passed = lambda seconds, tick, pos, note: passed.append(note)
    d.rest = lambda *_: rested.append(1)
    d.push = lambda pos, fw, to, *_: pushed.append(to)
    wait = lambda goal, pos, tick: d.rooms6(1.0, tick, pos, goal, (0.0, -1.0, 0.0))
    room, on_lift = (0.3, 109.5, 52.0), (0.5, 83.0, 40.0)
    d.s.update(threads={}, dev={}, vit_now=(1, 1, 1.0, 1.0), actors=[])
    assert wait("hall7", room, 500) and stood.pop()[0] == "hall7" and not passed    # (script 171 has not been seen yet)
    d.s["threads"] = {168: "", 171: ""}
    assert wait("hall7", room, 550) and stood.pop()[0] == "hall7" and not passed    # (there, but not woken yet)
    d.s["threads"] = {168: "", 171: "f33,f21,f0"}
    assert wait("hall7", room, 600) and stood.pop()[0] == "hall7" and not passed
    d.s.update(goal=drive.GOALS7.index(4016), passed=[("hall7", 590)])
    assert wait(4016, room, 610) and stood.pop()[0] == "hall7" and not passed and d.goals[d.s["goal"]] == "hall7"
    d.s["threads"] = {202: "f33,f21,f0"}
    assert wait("hall7", room, 640) and passed.pop() and not stood
    d.s["threads"] = {208: "", 224: "f5,f21,f0"}
    assert wait("yard7", drive.YARD7, 650) and stood.pop()[0] == "yard7" and not passed
    # (done once script 221 runs, which frees the south door, or that door opens, and the shield is full)
    was, d.s["threads"] = d.s.get("vit_now"), {208: "", 221: "f0", 224: "f6,f21,f0"}
    d.s["vit_now"] = (30.0, 70.0, 1.0, 0.4)
    assert wait("yard7", drive.YARD7, 655) and stood.pop()[0] == "yard7" and not passed
    d.s["vit_now"], d.s["threads"] = (30.0, 70.0, 1.0, 1.0), {208: "", 221: ""}
    assert wait("yard7", drive.YARD7, 660) and passed.pop() and not stood
    # (gone on from a save made before the door was free: back to the stand; and no more once it is free again)
    d.s.update(goal=drive.GOALS7.index(4022), passed=[("yard7", 655)], threads={208: "", 221: ""})
    assert wait(4022, drive.YARD7, 400) and stood.pop()[0] == "yard7" and d.goals[d.s["goal"]] == "yard7" and not passed
    d.s.update(goal=drive.GOALS7.index(4022), passed=[("yard7", 655)], threads={208: "", 221: "f0"})
    assert not wait(4022, drive.YARD7, 410) and d.s["south7"] == 410 and not wait(4022, drive.YARD7, 700) and not stood + passed
    d.s.pop("south7")
    d.s["vit_now"] = was
    # between the two doors: in the corner until script 233 runs or the door has been seen open, 300 ticks more, and the shield full
    for tick, up, runs_, shield_, done in ((670, 0.0, "", 1.0, False), (700, 0.0, "f16,f21,f0", 1.0, False), (900, 0.6, "f0", 1.0, False),
                                           (1010, 0.0, "", 0.6, False), (1020, 0.0, "", 1.0, True), (640, 0.0, "", 1.0, False),
                                           (660, 0.6, "", 1.0, False), (965, 0.0, "", 1.0, True)):
        d.s.update(dev={356: up}, threads={233: runs_}, vit_now=(30.0, 70.0, 1.0, shield_))
        assert wait("door7", drive.DOOR7, tick) and bool(passed) == done and [g for g, _ in stood] == ["door7"] * (not done), (tick, passed)
        passed.clear()
        stood.clear()
    assert wait("door7", (0.1, 36.0, 20.0), 1100) and passed.pop() and not stood
    d.s.pop("free7")
    d.s["vit_now"] = was
    d.s.update(goal=drive.GOALS7.index(4024), actors=[])
    for at_, last_, count in (((0.1, 33.0), (2.0, 38.7), 3), ((0.5, 38.0), (2.0, 38.7), 1), ((-1.5, 40.0), (-2.0, 38.9), 1)):
        way = d.cover(at_ + (20.0,))
        assert way and len(way) == count and math.dist(way[-1][:2], last_) < 0.01, (at_, way)
    # before the core: until script 236 runs; the A button once nobody has been near for 300 ticks, the scene's; and an enemy in
    # there is gone to by the door and round the middle on its own side
    d.s.update(goal=drive.GOALS7.index("core7"), dev={}, spent={}, threads={236: "", 252: "f13,f21,f0"}, vit_now=(1, 1, 1.0, 1.0))
    foe = [(5, 59, 6, (8.3, 3.0, 25.0), 2, 1.0)]
    sent.clear()
    for tick, who, runs_, presses, done in ((2000, foe, "", 0, False), (2290, [], "", 0, False), (2310, [], "", 1, False),
                                            (2400, [], "", 1, False), (2470, [], "", 2, False), (2480, [], "f15,f21,f0", 2, True)):
        d.s.update(actors=who, threads={236: runs_, 252: "f13,f21,f0"}, vit_now=(1, 1, 1.0, 0.5 if who else 1.0))
        assert wait("core7", drive.CORE7, tick) and bool(passed) == done and bool(stood) != done, (tick, passed, stood)
        assert "\n".join(sent).count("press a-button") == presses, (tick, sent)
        stood.clear()
    assert d.s["trail"] == [] == d.s["trail_full"]      # (the scene moves the unit: no way back from there)
    # (an enemy in there is gone to from the stand only)
    hunts, d.hunt = [], lambda *_: hunts.append(1) or True
    d.s.pop("stood7", None)
    d.s.update(actors=foe, threads={236: "", 252: "f13,f21,f0"}, vit_now=(1, 1, 1.0, 1.0))
    for at_, hunted in (((1.0, -14.0, 25.0), False), (drive.CORE7, True), ((1.0, -5.0, 25.0), True)):
        assert wait("core7", at_, 2600) and bool(hunts) == hunted and bool(stood) != hunted, (at_, hunts, stood)
        del hunts[:], stood[:]
    del d.hunt
    passed.clear()
    assert drive.DASH[4035] == (1.2, 0.25) and all(drive.DASH[q][0] < -50 for q in ("ride7", "core8", 4049, "fall7", 4050, 4051)) and 4053 not in drive.DASH and {4018, 4035} <= set(drive.NO_PEN)      # (its flyers passed by)
    assert "ride7" in drive.NO_SHOTS
    # where it runs through under fire a push is as long as the leg, not 14 ticks at a time as on any other way with heights
    for g, i, longest in ((4067, 2, 60), (4030, 1, 14)):
        way, pushes = drive.HINTS[g], []
        here, to, end = ((*d.unframe(q), q[2] + d.s["origin"][2]) for q in (way[i], way[i + 1], way[-1]))
        (dx, dy), run = (to[0] - here[0], to[1] - here[1]), drive.dxy(here, to)
        d.s.update(goal=drive.GOALS7.index(g), actors=[], hint_i=i, hint_fail=0)
        for k in ("search", "hint_off", "hint_line", "pending", "hint_shut"):
            d.s.pop(k, None)
        kept, d.push = d.push, lambda pos, fw, w, ticks, *_, **__: pushes.append(ticks) or d.s.update(pending={}) or True
        d.approach(g, ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), end, (1.0, 1.0, 1.0)), here, (dx / run, dy / run, 0.0), 4000, 1.0)
        d.push = kept
        del d.s["pending"]
        assert pushes and (pushes[0] > 14) == (longest > 14) and pushes[0] <= longest, (g, pushes, run)
    # behind the corner of the last building's ramp until squads 109 and 110 are off it, 120 ticks at least and 1,200 at most,
    # and with a full shield; a set back begins the wait anew; on the ramp itself no wait
    ramp = lambda *squads: [(i, q, 4, (151.0, -2.0, 29.4), 0) for i, q in enumerate(squads)]
    d.s.update(goal=drive.GOALS7.index(4067))
    for tick, squads, shield, z, held in ((5000, (109, 110), 1.0, 28.0, True), (5100, (), 1.0, 28.0, True), (5130, (), 1.0, 28.0, False),
                                          (5130, (), 0.5, 28.0, True), (5400, (110, 143), 1.0, 28.0, True), (5400, (143,), 1.0, 28.0, False),
                                          (5500, (110,), 1.0, 29.5, False), (6200, (110,), 1.0, 28.0, False), (4900, (), 1.0, 28.0, True)):
        d.s.update(actors=ramp(*squads), vit_now=(1, 1, 1.0, shield))
        assert bool(wait(4067, (155.5, -8.0, z), tick)) == held and [q[1][:2] for q in stood] == ([drive.LEE7[:2]] if held else []), (tick, squads, stood)
        stood.clear()
    d.s.update(actors=[], vit_now=(1, 1, 1.0, 1.0))
    # the lift in the core's middle: beside it until it is down, then onto its plate, and the action button at its control, looked
    # at, every 120 ticks until it goes up
    d.s.update(goal=drive.GOALS7.index("ride7"), actors=[])
    looks, d.look_to = [], lambda place, *_: looks.append(place) or len(looks) == 1
    sent.clear()
    for tick, at_, lift, place, presses in ((3000, (-0.1, 8.5, 30.0), 0.04, "SIDE7", 0), (3100, (-1.9, -4.3, 32.1), 0.0, "PLATE7", 0),
                                            (3200, drive.PLATE7, 0.0, None, 0), (3210, drive.PLATE7, 0.0, None, 1),
                                            (3300, drive.PLATE7, 0.0, None, 1), (3340, drive.PLATE7, 0.0, None, 2)):
        d.s["dev"] = {372: lift}
        assert wait("ride7", at_, tick) and not passed
        assert [q[:2] for _, q in stood] == ([getattr(drive, place)[:2]] if place else []), (tick, stood)
        assert "\n".join(sent).count("press x-button") == presses, (tick, sent)
        stood.clear()
    # (a step up to it before the second press, and no way back to the plate's middle for having taken it)
    assert "\n".join(sent).count("stick left 0 0.6") == 1 and sent.index("+0 stick left 0 0.6") > sent.index("+2t press x-button 30t"), sent
    assert wait("ride7", (0.0, 1.2, 32.4), 3350) and not stood and wait("ride7", (0.0, 1.2, 32.4), 3600) and stood.pop()
    assert wait("ride7", (0.0, 0.5, 38.0), 3400) and passed.pop() and set(looks) == {drive.CONTROL7}
    del d.look_to
    # (come off that floor: the way up to it again)
    d.s.update(goal=drive.GOALS7.index("ride7"), passed=[(4035, 2900)])
    assert wait("ride7", (3.0, -2.0, 25.0), 3500) and d.goals[d.s["goal"]] == 4035 and not d.s["passed"] and not stood
    d.s["goal"] = drive.GOALS7.index("core7")
    for x, side in ((8.3, 1), (-8.5, -1)):
        way = d.hunt_way((x, -0.5, 25.0), drive.CORE7)
        assert way and way[1][1] == -9.1 and all(q[0] * side >= 0 for q in way[2:]) and drive.dxy(way[-1], (x, -0.5)) < 4.0, way
    # an enemy is gone to in that room only
    d.s.update(goal=drive.GOALS7.index("hall7"), spent={})
    for place, foe in (((3.0, 100.0, 52.0), True), ((0.0, 90.0, 52.0), False), ((3.0, 100.0, 57.0), False)):
        d.s.update(hunted=None, actors=[(5, 0, 6, place, 2, 1.0)])
        d.approach = lambda *a, **k: False
        assert bool(d.hunt(1.0, 700, room, (0.0, -1.0, 0.0), 16.0)) == foe, place
    # the passage's end held until nobody has been near for 240 ticks; and no way back once the unit is on the lift
    foe = [(5, 0, 6, (0.0, 82.0, 52.0), 2, 1.0)]
    d.s.update(passed=[(4016, 700)], actors=foe)
    for tick, who, done in ((710, foe, False), (1000, foe, False), (1100, [], False), (1230, [], False), (1245, [], True)):
        d.s["actors"] = who
        assert wait("mouth7", (0.5, 91.2, 52.0), tick) and bool(passed) == done and bool(stood) != done, tick
        stood.clear()
    passed.clear()
    d.s.update(goal=drive.GOALS7.index("lift7"), trail=[(0.4, 90.8, 52.0)], retreat=1)
    d.plate(1250, (0.4, 90.8, 52.0))
    assert d.s["trail"] and "retreat" in d.s and not d.s["plate7"]
    d.plate(1260, (0.4, 86.0, 51.8))
    assert d.s["trail"] == [] and "retreat" not in d.s and d.s["plate7"]
    d.s["trail"] = [(0.0, 84.0, 46.0)]
    d.plate(1270, (0.0, 83.0, 46.0))
    assert d.s["trail"]
    # nor back up the ledge from the floor of the hall under it, once: what it walks there is kept
    d.plate(1280, (-9.8, 64.0, 22.0))
    assert d.s["trail"] and not d.s["floor7"]
    d.plate(1290, (-4.5, 61.4, 20.0))
    assert d.s["trail"] == [] and d.s["floor7"]
    d.s["trail"] = [(-3.1, 61.4, 20.0)]
    d.plate(1300, (-3.0, 60.0, 21.2))               # (a jump in it)
    assert d.s["trail"]
    # its cover there is behind the wall at the hall's north end, by the unit's own side
    d.s.update(goal=drive.GOALS7.index("yard7"), actors=[])
    for at_, first, count in (((-2.7, 55.0), (-3.1, 61.0), 4), ((2.7, 55.0), (3.1, 61.0), 4), ((-2.5, 64.0), (-3.0, 65.0), 3)):
        way = d.cover(at_ + (20.0,))
        assert way and len(way) == count and math.dist(way[0][:2], first) < 0.01 and math.dist(way[-1], drive.YARD7) < 0.05, (at_, way)
    assert d.cover((-9.8, 64.0, 22.0)) is None
    d.s.update(goal=drive.GOALS7.index("lift7"))
    assert wait("lift7", (0.2, 93.0, 52.0), 800) and stood.pop()[0] == "lift7" and not passed
    assert wait("lift7", on_lift, 900) and rested.pop() and not stood + passed + pushed
    assert wait("lift7", (4.0, 83.0, 40.0), 950) and pushed.pop()[0] == 0.0 and not stood + passed
    assert wait("lift7", (0.5, 83.0, 22.0), 990) and passed.pop() and not stood + pushed
    assert not wait(4018, on_lift, 990)
    # a fight's step ends on the bridge beside the lift's foot and on the plate, not over their sides
    for at_, way_, reach_, ok in (((-7.4, 80.69), 0.0, 1.1, False), ((-6.5, 82.1), 180.0, 0.6, True), ((-6.5, 81.9), -90.0, 0.6, False),
                                  ((-6.5, 82.1), -90.0, 1.1, False), ((0.0, 83.0), 0.0, 1.1, True), ((2.6, 83.0), 0.0, 1.1, False),
                                  ((-9.6, 80.0), 90.0, 1.1, True)):
        assert d.footing(at_ + (22.01,), math.radians(way_), reach_) == ok, (at_, way_, reach_)
    # nor over those of the gangway to that lift, or its end
    for at_, way_, ok in (((-0.2, 89.0), 180.0, False), ((-0.2, 89.0), 0.0, False), ((0.2, 88.8), -90.0, False), ((-0.2, 89.0), 90.0, True),
                          ((0.2, 90.5), 90.0, True)):
        assert d.footing(at_ + (52.01,), math.radians(way_), 1.1) == ok, (at_, way_)
    assert [d.in_shaft(q) for q in ((0.0, 83.0, 40.0), (-7.0, 82.0, 22.0), (-9.7, 82.0, 22.0), (0.0, 91.0, 52.0))] == [True, True, False, False]
    # with nothing left to fire it goes on from the shaft's foot, past everybody but one beside it, to the weapons in the hall
    # (and on the lift, where it also leaves the plate's side for its middle before it fights anybody 3 away)
    for goal_, at_, rounds_, near_, foe in ((4018, 0.0, (40, 0), 3.0, True), (4018, 0.0, (0, 0), 3.0, False), (4018, 0.0, (0, 0), 1.0, True),
                                            ("lift7", 0.0, (40, 0), 3.0, True), ("lift7", 0.0, (0, 0), 3.0, False),
                                            ("lift7", 3.0, (40, 0), 3.0, False), ("lift7", 3.0, (40, 0), 1.0, True),
                                            ("yard7", 0.0, (40, 0), 3.0, True), ("yard7", 0.0, (0, 0), 3.0, False)):
        df = drive.Driver([].extend, lambda: "", lambda text: None)
        df.begin4(1.0, 100, (1.08, 136.01, 53.9), 4013, "a check")
        df.s.update(goal=drive.GOALS7.index(goal_), team=1, rounds=rounds_, hit_at=995, actors_at=1000, weapon=0x30001,
                    actors=[(5, 16, 5, (at_ + near_, 83.0, 22.0), 3, 1.0)], actors_read=1000, plate7=goal_ == "lift7")
        assert bool(df.fight(1.0, 1000, (at_, 83.0, 22.0), (1.0, 0.0, 0.0))) == foe, (goal_, at_, rounds_, near_)


@check
def driver_seventh_top():
    """The seventh level from the top of its core's lift on: the floor there and the ways over it; the level's own objects found by
    their numbers; the three parts cut, each only while the script lets it be; the lift down again; and the waits after it."""
    drive = load_drive()
    assert [drive.top_floor(*q) for q in ((0.1, 0.5), (0.0, 9.0), (0.0, -3.3), (-8.7, 6.9), (8.7, 6.9), (5.5, 6.9), (20.0, 0.0), (0.0, 13.0))] == \
        [True, False, True, True, True, False, False, False]
    for line in drive.WEB7:
        for a, b in zip(line, line[1:]):
            assert 0.2 < drive.dxy(a, b) < 3.2 and abs(b[2] - a[2]) < 0.2 + 0.7 * drive.dxy(a, b), (a, b)
    logs, sent, passed, rested, looked = [], [], [], [], []
    d = drive.Driver(sent.extend, lambda: "", logs.append)
    d.begin4(1.0, 100, (1.08, 136.01, 53.9), 4013, "a check")
    for b in drive.BLADES7:
        way = d.web(drive._TOP7, b)
        assert way[0] == drive._TOP7 and drive.dxy(way[-1], b) < 2.0 and len(way) > 3, (b, way)
    assert d.web((7.9, 6.9, 93.6), (10.0, 5.2, 93.6)) == [(7.9, 6.7, 93.65), (10.5, 5.3, 93.65)]
    # the level's own objects: a pool of four, one another's number, one that hangs on something (its first flag clear), and a
    # place in the pool that is free
    held, pool, nodes = {}, 0x10000, 0x118
    def thing(at, number, place, body, proof=False):
        raw = bytearray(nodes + 0x40)
        raw[0x10a] = 0x80 if proof else 0
        struct.pack_into("<h", raw, 0xac, number)
        struct.pack_into("<f", raw, 0xec, body)
        struct.pack_into("<h", raw, 0x116, nodes)
        struct.pack_into("<3f", raw, nodes + 0x28, *place)
        held[at] = bytes(raw)
    def memory(at, size):
        for start, raw in held.items():
            if start <= at and at + size <= start + len(raw):
                return raw[at - start:at - start + size]
        return None
    d.memory = memory
    entries = bytearray(12 * drive.POOL_SIZE)
    for i, (number, salt, flags) in enumerate(((93, 0x100, 0), (378, 0x101, 1), (5, 0x102, 1), (92, 0, 0))):
        struct.pack_into("<HBBII", entries, 12 * i, salt, flags, 0, 0, 0x40000 + 0x1000 * i)
        thing(0x40000 + 0x1000 * i, number, (8.0, 7.0 + i, 95.0), 1.0)
    held[pool] = bytes(entries)
    got = d.named(500, {drive.POOL: pool}, (378, 93, 379, 92))
    assert sorted(got) == [93, 378] and got[93]["place"] == (8.0, 7.0, 95.0) and got[378]["handle"] == 0x1010001 and got[378]["body"] == 1.0, got
    assert d.named(520, {}, (378,)) == {}
    # at the lift's top: wait till it has stopped; a blade first; to the part; a blow at it, by the trigger and the button in turn,
    # and none while the machine swings
    d.passed = lambda seconds, tick, pos, note: passed.append(note)
    d.rest = lambda *_: rested.append(1)
    d.look_to = lambda place, *_: looked.append(place)
    walked = []
    d.walk_web = lambda name, place, near, *_: walked.append(name) or drive.dxy(place, _[2]) <= near
    d.s.update(team=1, goal=drive.GOALS7.index("cut7"), globals={3: 0, 30: 0, 36: 0}, dev={372: 0.5}, actors=[])
    fw, blade = (0.0, 1.0, 0.0), 0xe0010004
    slot = drive.magazine_specs(1)[0]
    reads = {drive.POOL: pool, drive.BLADE_TYPE: blade, drive.HELD: 0}
    d.cut7(1.0, 600, reads, (0.0, 0.5, 60.0), fw)
    assert rested.pop() and not walked
    d.s["dev"] = {372: 1.0}
    del sent[:]
    for n in range(8):
        d.cut7(1.0, 700 + 20 * n, reads, drive._TOP7, fw)
    assert set(walked) == {"a blade"} and not sent, (walked, sent)
    d.cut7(1.0, 900, reads, d.s["blade7"], fw)
    assert "\n".join(sent).count("press x-button") == 1
    del sent[:], walked[:]
    reads[slot] = blade
    near = (8.0, 6.0, 93.65)
    d.cut7(1.0, 1000, reads, near, fw)
    assert walked == ["part 378"] and sent == ["+0 press y-button 4t"]          # (another weapon is in hand)
    reads[drive.HELD] = 1
    del sent[:]
    for tick in (1100, 1120, 1145):
        d.cut7(1.0, tick, reads, near, fw)
    assert [q.split()[2] for q in sent] == ["right-trigger", "b-button"] and looked[-1] == (8.0, 7.0, 95.0), sent
    d.s["globals"] = {3: 0, 30: 0, 36: 1}
    del sent[:]
    d.cut7(1.0, 1300, reads, near, fw)
    assert rested.pop() and not sent
    thing(0x41000, 378, (8.0, 8.0, 95.0), 1.0, True)
    d.s["globals"] = {3: 0, 30: 1, 36: 0}
    d.cut7(1.0, 1350, reads, near, fw)
    assert rested.pop() and not sent                                            # (nor while the part itself is proof against harm)
    thing(0x41000, 378, (8.0, 8.0, 95.0), 0.0)
    d.s["globals"] = {3: 0, 30: 1, 36: 1}
    d.cut7(1.0, 1400, reads, near, fw)
    assert rested.pop() and not sent and not passed                             # (that part is cut, and no other one is there)
    d.s["globals"] = {3: 1}
    d.cut7(1.0, 1410, reads, near, fw)
    assert passed.pop() and not sent
    # down again: to the plate, the action button at its control every 120 ticks, over once it is below
    d.s["goal"] = drive.GOALS7.index("down7")
    d.down7(1.0, 1500, reads, near, fw)
    assert walked[-1] == "the plate" and not sent
    for tick, count in ((1600, 1), (1660, 1), (1730, 2)):
        d.down7(1.0, tick, reads, (drive.PLATE7[0], drive.PLATE7[1], 92.1), fw)
        assert "\n".join(sent).count("press x-button") == count, (tick, sent)
    del rested[:]
    d.down7(1.0, 1790, reads, (0.0, 0.5, 88.0), fw)
    assert rested.pop() and "\n".join(sent).count("press x-button") == 2
    # (the floor let down by 2.5 after the third cut: a unit on it is not on its way down)
    thing(0x42000, 393, drive.HANG7, 1.0)
    held[0x42000] += struct.pack("<13f", 1.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 112.3)
    held[0x42000] = held[0x42000][:nodes + 0x34] + held[0x42000][-0x34:]
    d.s.pop("named")
    d.down7(1.0, 1795, reads, (9.5, -3.3, 89.6), fw)
    assert walked[-1] == "the plate" and not rested and abs(d.swung((0.0, 0.5, 92.1))[2] - 89.6) < 0.01, (walked, rested)
    d.s.pop("hung7")
    d.down7(1.0, 1800, reads, (0.0, 0.5, 34.9), fw)
    assert passed.pop()
    # the core once more: to its north door, whoever is there
    # (the landing under the core: each place of its known ways is on it, with 0.2 to spare for the rounding of its lines, and the two
    # places where runs went off its inner side are not)
    for goal in (4050, 4051, 4053):
        for x, y, z in drive.HINTS[goal]:
            assert z < 11.0 or any(drive.under_core(x + i, y + j) for i in (-0.2, 0.0, 0.2) for j in (-0.2, 0.0, 0.2)), (goal, x, y)
    assert not drive.under_core(6.72, -4.19) and not drive.under_core(-1.24, 6.31) and drive.under_core(7.9, -5.1)
    d.s["seventh"] = d.s["sixth"] = True
    assert d.footing((7.2, -4.8, 13.4), math.radians(-45), 0.6) and not d.footing((7.2, -4.8, 13.4), math.radians(135), 0.6)
    # (the floor swings with each cut: it lies here as after two, and the walk over it from the south to the last part in the east
    # is made in steps of 14 ticks at most, each to a place that is floor where the floor now is)
    for swings in (False, True):
        dw, texts, steps = drive.Driver([].extend, lambda: "", lambda text: texts.append(text)), [], []
        dw.begin4(1.0, 100, (1.08, 136.01, 53.9), 4013, "a check")
        dw.s["goal"] = drive.GOALS7.index("cut7")
        if swings:
            dw.s["hung7"] = ((0.989, 0.003, 0.150), (-0.016, 0.996, 0.086), (-0.150, -0.087, 0.985)), drive.HANG7
        there = dw.swung((0.0, 0.5, 92.1))
        assert drive.dxy(there, (0.0, 0.5)) > 3.5 if swings else there == (0.0, 0.5, 92.1), there
        assert math.dist(dw.swung(there, True), (0.0, 0.5, 92.1)) < 0.2
        push = dw.push
        dw.face = lambda *_: False
        dw.push = lambda pos, fw, to, ticks, *a, **k: jumps.append(a[2:]) or steps.append((to, ticks)) or push(pos, fw, to, ticks, *a, **k)
        at, part, tick, jumps = dw.swung((-0.6, -13.4, 93.65)), dw.swung((13.0, 7.3, 93.65)), 3000, []
        dw.s["seventh"] = True
        while not dw.walk_web("part 380", part, 1.3, 1.0, tick, at, fw) and tick < 9000:
            if dw.s["pending"]["t0"] == tick:
                to = dw.swung((*steps[-1][0][:2], at[2]), True)
                assert drive.top_floor(*to[:2]) or min(drive.dxy(to, q) for q in dw.s["web"]["way"]) < 0.3, (tick, to)
                go = min(1.0, steps[-1][1] * drive.SPEED / max(drive.dxy(steps[-1][0], at), 0.01))
                at = tuple(a + go * (b - a) for a, b in zip(at[:2], steps[-1][0])) + (at[2],)
            tick += 10
        assert tick < 9000 and len(steps) > 15 and max(n for _, n in steps) <= 14, (swings, tick, at, len(steps))
        assert not any("under or over" in q for q in texts), texts
        # (what blocks a step is not jumped at, there or on the landing under the core; on the core's own floor it is)
        dw.reset_walk()
        dw.s["hint_fail"], dw.s["hint_i"] = 1, 1
        del jumps[:]
        dw.walk_web("part 378", dw.swung((0.0, -14.95, 94.3)), 1.3, 1.0, tick + 100, at, fw)
        assert not any(q and q[0] for q in jumps), jumps
        assert [dw.brink(q) for q in ((9.9, -2.9, 13.5), (0.0, 0.7, 24.5), dw.swung((0.0, 0.5, 92.1)))] == [True, False, True]
    # (with the blade: whoever stands near on its own level is turned to and struck, once in 30 ticks; not one that flies, nor one
    # farther off or on another level, for the blow carries the unit to its mark; and the gun is changed for the blade first)
    ds = drive.Driver(sent.extend, lambda: "", logs.append)
    ds.s.update(team=1, seventh=True, goal=drive.GOALS7.index("cut7"), vit_now=(1, 1, 1.0, 0.5))
    turned, at = [], (0.0, 0.5, 92.1)
    ds.look_to = lambda place, *_: turned.append(place) or len(turned) == 1
    for who in ((1.5, 0.5, 94.6), (3.0, 0.5, 92.1), (1.5, 0.5, 91.3)):
        ds.s["actors"] = [(7, 68, 4, who, 3, 1.0)]
        assert not ds.strike7(2000, at, fw, True) and not turned, who
    ds.s["actors"] = [(6, 69, 5, (0.5, 0.5, 94.0), 3, 1.0), (7, 68, 4, (1.5, 0.5, 92.2), 3, 1.0), (8, 68, 4, (-1.9, 0.5, 92.1), 3, 1.0)]
    del sent[:]
    for tick, pulls in ((2000, 0), (2004, 1), (2008, 1), (2032, 1), (2036, 2)):
        assert ds.strike7(tick, at, fw, True) and sum("right-trigger" in q for q in sent) == pulls, (tick, sent)
    assert set(q[:2] for q in turned) == {(1.5, 0.5)} and ds.s["cutting"] == 2036, turned
    assert ds.strike7(2040, at, fw, False) and "y-button" in sent[-1], sent
    # (and on that floor it comes before the stand after a set back, the way back on a low shield and the gun's fight)
    calls = []
    for name in ("cut7", "restored", "shield", "fight"):
        setattr(ds, name, lambda *_, name=name: calls.append(name) or True)
    ds.s.update(play=1.0, passed=[("ride7", 1900)], max_tick=2040, restored={"tick": 2030, "n": 3}, actors=[], origin=drive.START6, fa=0.0, fixed=None,
                fa_settled=True, goals15=True, sixth=True, fourth=True)
    ds.play(9.0, 2044, {drive.VOLUMES: 130}, None, at, fw)
    assert calls == ["cut7"], calls
    # (nor does a unit stand after a set back where nobody is fought)
    for goal, stands in (("core8", False), (4053, True)):
        dr = drive.Driver([].extend, lambda: "", lambda text: None)
        dr.s.update(goal=drive.GOALS7.index(goal), seventh=True, vit_now=(1, 1, 1.0, 1.0), restored={"tick": 3000, "n": 2})
        assert dr.restored(9.0, 3010, at) is stands and ("restored" in dr.s) is stands, goal
    stood, pushed = [], []
    d.stand_at = lambda goal, place, *_: stood.append(goal)
    d.push = lambda pos, fw, to, *_, **k: pushed.append(to)
    wait = lambda goal, pos, tick: d.back7(1.0, tick, pos, goal, fw)
    d.hunt = lambda *_: False
    foe = [(5, 0, 6, (3.0, 3.0, 25.0), 2, 1.0)]
    d.s.update(actors=foe, threads={278: "f1"}, vit_now=(1, 1, 1.0, 1.0))
    assert wait("core8", (-4.4, 0.4, 25.0), 2000) and stood.pop() and not passed
    assert wait("core8", drive.STAND8, 2100) and passed.pop() and not stood
    assert wait("core8", (1.4, 13.4, 25.0), 2200) and passed.pop() and not stood
    # (on the floor above that door nothing is waited for: down the ramp and off its side, by the lead's places in turn)
    up = drive.Driver([].extend, lambda: "", lambda text: None)
    up.s.update(goal=drive.GOALS7.index("core8"), seventh=True, sixth=True, fourth=True, origin=drive.START6, fa=0.0, passed=[("down7", 100)], play=1.0)
    lead, rests = drive.LEADS["core8"][0][0], []
    up.rest = lambda *_: rests.append(1)
    assert 5.0 < lead[0][2] + drive.START6[2] - drive.STAND8[2] < 6.0 and abs(lead[-1][2] + drive.START6[2] - drive.STAND8[2]) < 0.6
    here, facing, tick, off = (0.19, 7.46, 30.01), fw, 2000, None
    while tick < 6000 and up.s["goal"] == drive.GOALS7.index("core8"):
        up.s.pop("pending", None)
        assert up.back7(1.0, tick, here, "core8", facing)
        went = up.s.get("pending")
        if went and went["why"] != "look":
            # (a made-up floor: the ramp from 30.0 down to 28.65, nothing past its inner side, and the lower floor there)
            x, y = went["target"][:2]
            low = here[2] < 26.0 or y < 5.95
            off = off or (here if low else None)
            here = (x, y, 24.7 if low else 28.65 + (min(max(y, 6.05), 6.9) - 6.05) / 0.85 * 1.35)
        elif up.s.get("hint_i", 9) < len(lead):         # (the view first: turned here as the push asks)
            to = lead[up.s["hint_i"]]
            far = max(math.dist(to[:2], here[:2]), 0.01)
            facing = ((to[0] - here[0]) / far, (to[1] - here[1]) / far, 0.0)
        else:
            facing = ((drive.STAND8[0] - here[0]), (drive.STAND8[1] - here[1]), 0.0)
            facing = tuple(v / max(math.hypot(*facing[:2]), 0.01) for v in facing)
        tick += 100
    assert up.s["goal"] > drive.GOALS7.index("core8") and not rests and off and math.dist(off[:2], lead[1][:2]) < 0.7, (here, tick, off, rests)
    up.stand_at("core8", (0.1, 7.5, drive.STAND8[2] - drive.START6[2]), 1.0, 9000, (0.19, 7.46, 24.5), fw, 1.0, 1.5)
    assert rests, "on the door's own floor the stand is a stand"
    assert wait("fall7", (0.1, 12.0, 25.0), 5000) and stood.pop() and not pushed and not passed
    assert wait("fall7", (0.1, 14.7, 25.0), 5100) and pushed.pop()[1] > 15.0 and not stood
    assert wait("fall7", (0.1, 15.5, 15.0), 5200) and passed.pop()
    del sent[:]
    d.s["passed"] = [("fly7", 5300)]
    d.s["seat"] = 5
    assert wait("land7", (110.0, 0.0, 27.4), 5400) and not passed and sent.pop() == "+0 press a-button 4t"
    d.s["seat"] = None
    assert wait("land7", (114.7, -8.2, 26.5), 5420) and passed.pop()
    # the flight: from the seat on along its places, the nose on the next one, and over in the hall's volume
    df = drive.Driver([].extend, lambda: "", lambda text: None)
    df.begin4(1.0, 100, (1.08, 136.01, 53.9), 4013, "a check")
    out = []
    df.send_timed = lambda lines, *_: out.append(lines)
    df.s.update(goal=drive.GOALS7.index("scene7"), seat={"handle": 9, "seat": 0}, view=(0.0, 0.0), fw_seen=(1.0, 0.0, 0.0), globals={})
    x, y, z = -0.5, -18.2, 12.0
    for k in range(400):
        df.fly(1.0, 6000 + 10 * k, (x, y, z))
        if df.goals[df.s["goal"]] == "land7":
            break
        to = drive.FLY7[df.s["fly"]["i"]]
        far = math.dist((x, y, z), to)
        x, y, z = (a + min(1.5, far) * (b - a) / max(far, 0.1) for a, b in zip((x, y, z), to))
        df.s["view"] = (math.degrees(math.atan2(to[1] - y, to[0] - x)), 0.0)
    assert df.goals[df.s["goal"]] == "land7" and x > 104.0 and any("stick left 0 1.00" in q for lines in out for _, q in lines), (k, x, y, z)
    # (on the line: ahead of the unit wherever it is, over a place onto the next stretch; and back a place once it has stood twice)
    line = ((0.0, 0.0, 0.0), (10.0, 0.0, 0.0), (10.0, 10.0, 0.0))
    for i_, at_, to_ in ((1, (2.0, 0.0, 5.0), (6.0, 0.0, 0.0)), (1, (8.0, 0.0, 5.0), (10.0, 2.0, 0.0)), (2, (10.0, 9.0, 0.0), (10.0, 10.0, 0.0))):
        assert math.dist(df.along(line, i_, at_, 4.0), to_) < 0.01, (i_, at_, to_)
    df.s.update(goal=drive.GOALS7.index("fly7"))
    del logs[:]
    df.log = logs.append
    df.fly(1.0, 11000, (100.0, 0.0, 41.0))
    for k in range(1, 40):
        df.fly(1.0, 11000 + 10 * k, (100.0, 0.0, 41.0))
        if df.s["fly"].get("away"):
            break
    assert df.s["fly"]["away"] > 11000 + 10 * k and "\n".join(logs).count("it stands at") == 2, (k, logs)
    # the last room: the scenes skipped once nobody has been near for 300 ticks; and the level's end seen by the next one's volumes
    del sent[:]
    for tick, who, presses in ((6000, foe, 0), (6200, [], 0), (6310, [], 1), (6400, [], 1), (6470, [], 2)):
        d.s["actors"] = [(5, 0, 6, (130.0, 1.0, 40.0), 2, 1.0)] if who else []
        assert wait("boss7", (126.0, 0.1, 40.0), tick) and sum("a-button" in q for q in sent) == presses and not passed, (tick, sent)
    # (of three as strong as each other the one its script waits for, though the others are nearer; the others once it is gone)
    three = [(1, 137, 6, (127.0, 0.1, 40.0), 3, 2.0), (2, 136, 6, (128.0, 0.1, 40.0), 3, 2.0), (3, 135, 6, (131.0, 0.1, 43.0), 3, 2.0)]
    del d.hunt                                               # (the driver's own again)
    d.s.update(goal=drive.GOALS7.index("boss7"), team=1, seventh=True)
    assert d.wanted(three) == three[2:] and d.wanted(three[:2]) == three[:2]
    for who, them in ((3, three), (1, three[:2])):
        for k in ("fight", "hunted", "hunts", "spent"):
            d.s.pop(k, None)
        d.s["actors"] = them
        del logs[:]
        assert d.hunt(1.0, 7000, (126.0, 0.1, 40.0), (1.0, 0.0, 0.0), 40.0) and "to the enemy %d (squad" % who in logs[0], (who, logs)
        assert d.fight(1.0, 7000, (126.0, 0.1, 40.0), (1.0, 0.0, 0.0)) and d.s["fight"]["target"] == who, (who, d.s["fight"])
    d.s["goal"] = drive.GOALS7.index(4083)
    assert d.wanted(three) == three
    del d.passed
    d.s.update(play=1, goal=drive.GOALS7.index("boss7"), passed=[(4083, 5900)])
    d.sample(9000.0, 5, {drive.VOLUMES: 121, drive.PLACE: struct.pack("<3f", 1.0, 2.0, 3.0), drive.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)})
    # (the eighth level begins by itself: from there on it is later.py's)
    assert d.goals[d.s["goal"]] == 5008 and "goal boss7 done" in logs[-2] and "the eighth level's play begins" in logs[-1], logs[-4:]


@check
def driver_fifth_level():
    """The level after the fourth: begun once its opening scene is over or from a kept save, its goals and known
    ways joined end to end, no vehicle taken there, and stood at its last goal's end."""
    drive = load_drive()
    goals = [g for g in drive.GOALS5 if isinstance(g, int)]
    assert drive.GOALS5[-3:] == ("platform5", "aboard5", "end5") and len(set(goals)) == len(goals)
    assert not set(goals) & set(drive.GOALS + drive.GOALS4)
    assert all(0 <= g - drive.FIFTH < drive.VOLUMES5 and g in drive.HINTS and drive.DWELL[g] == 5 for g in goals)
    last = None
    for g in goals:
        way = drive.HINTS[g]
        assert last is None or drive.dxy(last, way[0]) < 3.0, (g, last, way[0])
        for a, b in zip(way, way[1:]):
            long, up = drive.dxy(a, b), b[2] - a[2]     # (a slope, a step or a jump up, or the one drop into the yard)
            assert 0.2 < long < 30.0 and (abs(up) < 0.3 * long + 0.9 or -3.5 < up < 0.0 and long < 1.0), (g, a, b)
            assert len(b) == 3 or b[3] == "jump" and 0.5 < b[2] - a[2] < 1.2, (g, a, b)
        last = way[-1]
    # the hole in the road and the wall before it are gone round
    for g in (2009, 2011, 2010, 2012):
        for a, b in zip(drive.HINTS[g], drive.HINTS[g][1:]):
            for k in range(41):
                x, y = (a[i] + k / 40.0 * (b[i] - a[i]) for i in (0, 1))
                assert not (403.5 < x < 408.5 and y < 951.0) and not (384.5 < x < 388.5 and y < 950.3), (g, x, y)
    at4 = lambda q: struct.pack("<3f", *(a + b for a, b in zip(drive.START4, q)))

    def world(place, count=drive.VOLUMES5):
        return {drive.VOLUMES: count, drive.PLACE: at4(place), drive.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)}
    for close in (True, False):                     # (the ticks begin again after the opening scene, or go on)
        logs, sent = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.s["lvl"] = 1.0
        d.begin4(1.0, 50000, [a + b for a, b in zip(drive.START4, (96.0, 953.0, -11.0))], 1079, "a check")
        d.s.update(goal=len(drive.GOALS4) - 1, passed=[(1065, 53009)])
        sec = 4601.0
        d.sample(sec, 53064, world((96.0, 953.0, -11.0), drive.VOLUMES4))
        for tick in range(4, 2019, 60):
            sec += 2.0
            d.sample(sec, tick, world((166.1, 957.1, -5.4)))
            assert not d.s.get("fifth"), (tick, logs)
        later = range(3, 100, 30) if close else range(2030, 2500, 60)
        for tick in later:
            sec += 2.0
            d.sample(sec, tick, world((167.35, 951.2, -5.43)))
        assert d.s.get("fifth") and d.goals[d.s["goal"]] == 2003 and "the fifth level's play begins" in "\n".join(logs), logs
        # no vehicle there: a seat is left, none is looked for
        assert not d.board(4000, {}, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and not d.fetch(4000, {}, (0.0, 0.0, 0.0))
    # the deck's doors: waited for until global 33 is set, 6,000 ticks at most; no wait where it is not read
    d.s.update(goal=drive.GOALS5.index(2061), passed=[(2033, 7000)], globals={33: 0})
    assert "global 33 not set" in d.hold(2061, 7100) and d.hold(2105, 7100) is None
    d.s["globals"][33] = 1
    assert d.hold(2061, 7200) is None and d.s.pop("hold_open") == 2061
    for g33, tick in ((0, 13000), (None, 7100)):
        d.s["globals"][33] = g33
        assert d.hold(2061, tick) is None and d.s.pop("hold_open") == 2061
    # the hall's door before volume 32: waited for until global 26 is set, 9,000 ticks at most, in the niche's north end
    d.s["globals"][26] = 0
    assert "global 26 not set" in d.hold(2032, 7100) and d.hold(2032, 16100) is None and d.s.pop("hold_open") == 2032
    pushes, where = [], [985.0, 711.6, -18.37]
    d.push = lambda pos, fw, target, ticks, tick, why, **_: pushes.append((d.frame(target)[:2], ticks))
    world_of = lambda: tuple(a + b for a, b in zip(drive.START4, where))
    d.s.pop("pending", None)
    assert d.shelter(2032, 7100, world_of(), (1.0, 0.0, 0.0)) and drive.dxy(pushes[-1][0], drive.SHELTER[2032][0]) < 0.01, pushes
    where[:2] = 986.8, 713.1
    assert d.shelter(2032, 7140, world_of(), (1.0, 0.0, 0.0)) and drive.dxy(pushes[-1][0], drive.SHELTER[2032][1]) < 0.01, pushes
    where[:2] = 987.4, 714.4
    assert not d.shelter(2032, 7180, world_of(), (1.0, 0.0, 0.0)) and len(pushes) == 2, pushes
    where[:2] = 984.0, 711.0                        # (a fight moved it: there again, but not for ever)
    assert not d.shelter(2032, 7300, world_of(), (1.0, 0.0, 0.0))
    assert sum(d.shelter(2032, 7340 + 40 * i, world_of(), (1.0, 0.0, 0.0)) for i in range(15)) == 12 and len(pushes) == 14, pushes
    assert not d.shelter(2061, 7400, world_of(), (1.0, 0.0, 0.0))
    d.s["globals"][26] = 1
    assert d.hold(2032, 7100) is None and d.s.pop("hold_open") == 2032
    # the hall before volume 29: a run with any shield, for 1,800 ticks, and no way back for the shield's sake
    box_ = (None, None, None, None, (7.0, 8.0, 2.2))
    keep_, drive.local, drive.centre = (drive.local, drive.centre), lambda p, b: (3.0, 4.0, 0.1), lambda b: at4_(985.0, 712.0, -18.4)
    at4_ = lambda *q: tuple(a + b for a, b in zip(drive.START4, q))
    try:
        for goal_, shield_, runs in ((2029, 0.2, True), (2031, 0.2, False)):
            dr = drive.Driver([].extend, lambda: "", lambda text: None)
            dr.s.update(d.s, goal=drive.GOALS5.index(goal_), vit_now=(1, 1, 1.0, shield_), actors=[])
            for k in ("rush", "rushed", "retreat", "take", "low_at"):
                dr.s.pop(k, None)
            assert dr.rush(1.0, 8000, at4_(960.0, 707.0, -18.5), goal_, box_) == runs, goal_
            assert not runs or dr.rush(1.0, 9700, at4_(960.0, 707.0, -18.5), goal_, box_) and not dr.rush(1.0, 9801, at4_(960.0, 707.0, -18.5), goal_, box_)
            dr.s.pop("rushed", None)
            dr.s.update(trail=[at4_(940.0 + i, 707.0, -18.5) for i in range(20)], trail_full=[True] * 20)
            assert dr.shield(1.0, 9900, at4_(960.0, 707.0, -18.5), (1.0, 0.0, 0.0)) != runs, goal_
    finally:
        drive.local, drive.centre = keep_
    # the yard's weapon: not from the ledge over it, by the ledge's end, and straight from its own floor
    d.s.update(goal=drive.GOALS5.index(2024), rounds=(15, 0), arms={})
    for at_, first in (((821.3, 789.24, -19.46), None), ((807.5, 786.9, -18.8), (807.85, 786.25)), ((812.0, 784.6, -20.0), (811.0, 785.3))):
        got = d.arms(7500, tuple(a + b for a, b in zip(drive.START4, at_)), True)
        assert (got and drive.dxy(got[0], first) < 0.01) if first else got is None, (at_, got)
    # a weapon that bursts is not fired at one that does not see the unit, nor before the view is on it, nor at arm's length
    for blast, off, sight, d_, fires in ((None, 5.0, 2, 8.0, True), (7, 5.0, 2, 8.0, False), (7, 0.0, 2, 8.0, True),
                                         (7, 0.0, 0, 8.0, False), (None, 0.0, 0, 8.0, True), (7, 0.0, 2, 1.8, False)):
        sent = []
        df = drive.Driver(sent.extend, lambda: "", lambda text: None)
        df.s.update(origin=(0.0, 0.0, 0.0), fa=0.0, team=1, vit_now=(1, 1, 1, 0.9), goal=0, passed=[], weapon=7, blast=blast, rounds=(6, 0))
        df.look_held, df.now = [0.0, 0.0], 10.0
        df.aim = lambda f, a, pos, yaw, pitch: (0.1, 0.0, 0.05, (off, 0.0))
        foe = (3, 49, 3, (d_, 0.0, 0.0), sight, 1.0)
        df.aim_and_fire({"t0": 900, "pushes": 0, "bursts": 0, "at_it": 0, "target": 3}, 1000, (0.0, 0.0, 0.0), 0.0, 0.0, d_, foe, [foe])
        assert any("down right-trigger" in line for line in sent) == fires, (blast, off, sight, d_, sent)
    # past the last volume: to the passage and a stand there until global 18 is set, then to the ledge
    d = drive.Driver(lambda lines: None, lambda: "", logs.append)
    d.begin4(1.0, 9000, [a + b for a, b in zip(drive.START4, drive.HINTS[2066][-1])], "platform5", "a check")
    d.s["lvl"], walked = 1.0, []
    d.approach = lambda goal, b, *_: walked.append((goal, d.frame(drive.centre(b))[:2]))
    d.rest = lambda *_: walked.append("rest")
    for i, (place, g18, want) in enumerate((
            (drive.HINTS[2066][-1], 0, ("platform5", drive.WAIT5)), (drive.WAIT5, 0, "rest"), (drive.WAIT5, 1, None),
            (drive.WAIT5, 1, ("aboard5", drive.LEDGE5)), (drive.LEDGE5, 1, "rest"))):
        walked.clear()
        d.sample(20.0 + 2 * i, 9100 + 60 * i, dict(world(place), **{drive.global_spec(18): g18}))
        assert walked[-1:] == ([] if want is None else ["rest"] if want == "rest" else walked[-1:]), (i, walked, logs[-3:])
        assert want in (None, "rest") or walked[-1][0] == want[0] and drive.dxy(walked[-1][1], want[1]) < 0.1, (i, walked)
    # the platform, out of a made-up pool: the machine of the level's first type
    head, types, raw = 0x1000, 0x9000, bytearray(0x100)
    struct.pack_into("<I", raw, 0, 0xe1230045)
    struct.pack_into("<9f", raw, 0x64, *(a + b for a, b in zip(drive.START4, (1070.0, 620.0, -22.0))), 0.0, 1.0, 0.0, 0.0, 0.0, 1.0)
    pool = bytearray(12 * drive.POOL_SIZE)
    struct.pack_into("<HBBII", pool, 12 * 7, 0xe001, 1, 7, 0, 0x5000)
    raw[0x100:] = bytes(0x18)
    struct.pack_into("<h", raw, 0x116, 0x400)
    body = [1.0, 0.0, 1.0, 0.0, -1.0, 0.0, 0.0, 0.0, 0.0, 1.0] + [a + b for a, b in zip(drive.START4, (1070.0, 620.0, -11.0))]
    held = {head: bytes(pool), types + 4: struct.pack("<I", 0xe1230045), 0x5000: bytes(raw), 0x5400: struct.pack("<13f", *body)}
    d.memory = lambda at, size: held.get(at, b"")[:size] or None
    d.s.pop("platform", None)
    logs.clear()
    got = d.platform(9500, {drive.POOL: head, drive.MACHINE_TYPES: types}, drive.START4)
    assert math.dist(d.frame(got["place"]), (1070.0, 620.0, -22.0)) < 0.01 and got["ahead"][1] == 1.0, got
    assert "facing 90 degrees" in logs[-1] and d.platform(9530, {}, drive.START4) is got, logs
    assert math.dist(d.frame(d.on_platform((2.0, 1.0, 3.0))), (1069.0, 622.0, -8.0)) < 0.01, d.on_platform((2.0, 1.0, 3.0))
    assert d.platform(9560, {drive.POOL: head, drive.MACHINE_TYPES: types}, drive.START4)["still"] == 9500
    # across to it: not before it has stood 120 ticks, not from too far; then down inside it, and to those left there
    reads = {drive.POOL: head, drive.MACHINE_TYPES: types}
    held[0x5400] = struct.pack("<13f", *(body[:10] + [a + b for a, b in zip(drive.START4, (1074.5, 629.0, -11.5))]))
    ledge, sent, asked = [a + b for a, b in zip(drive.START4, drive.LEDGE5)], [], []
    d.send, d.hunt = sent.append, lambda *_: asked.append("hunt")
    d.approach = lambda goal, b, pos, fw, tick, sec, hints: asked.append((goal, b, hints[goal])) or drive.inside(pos, b)
    d.s.pop("platform")
    d.s.pop("pending", None)
    fw = (1.0, 0.0, 0.0)
    for tick in (10000, 10060, 10119, 10180):
        d.platform(tick, reads, ledge)
        assert d.aboard(100.0, tick, ledge, fw) == (tick == 10180) and bool(sent) == (tick == 10180), (tick, sent)
    assert any("a-button" in l for l in sent[0]) and "across to the platform" in logs[-1], (sent, logs[-1])
    x, y = (float(v) for v in sent[0][0].split()[3:])
    assert abs(x) < 0.45 and y > 0.0 or x > 0.9, sent[0]               # (the platform is to the unit's right: south)
    assert d.aboard(101.0, 10190, ledge, fw) and len(sent) == 1         # (the push is let end)
    assert not d.aboard(102.0, 10400, [ledge[0] - 30.0] + ledge[1:], fw)
    # from farther back on the ledge it goes to the rim first, slowly and with no jump
    for aside, back, jumps, to in ((0.0, 1.45, False, (0.0, 0.0)), (-0.6, 0.9, False, (0.0, 1.1)), (0.2, 0.2, True, None)):
        d.s.pop("pending", None)
        sent.clear()
        assert d.aboard(102.5, 10400, [ledge[0] + aside, ledge[1] + back, ledge[2]], fw), (aside, back)
        assert any("a-button" in l for l in sent[0]) == jumps, (aside, back, sent)
        assert jumps or math.hypot(*(float(v) for v in sent[0][0].split()[3:])) < 0.6, sent
        assert jumps or drive.dxy(d.s["pending"]["target"], (ledge[0] + to[0], ledge[1] + to[1])) < 0.01, d.s["pending"]
    d.s.pop("pending", None)
    sent.clear()
    # somebody on its upper floor: the stand at the rim until they are gone for a while, for so long at most
    d.look_at, d.s["team"] = lambda *_, **__: False, 1
    foe = lambda q: (3, 84, 3, d.on_platform(q), 3, 1.0)
    jumped = lambda: any("a-button" in l for lines in sent for l in lines)
    for q, held in (((2.0, 0.5, 3.0), True), ((2.0, 0.5, 1.2), False)):
        d.s.update(actors=[foe(q)], rim5=None)
        d.s.pop("pending", None)
        sent.clear()
        assert d.aboard(102.6, 10400, ledge, fw) and jumped() != held, (q, sent)
    d.s.update(actors=[foe((2.0, 0.5, 3.0))], rim5=None)
    for tick, up, held in ((11000, True, True), (11060, True, True), (11120, False, True), (11240, False, False)):
        d.s["actors"] = [foe((2.0, 0.5, 3.0))] if up else []
        d.s.pop("pending", None)
        sent.clear()
        assert d.aboard(102.7, tick, ledge, fw) and jumped() != held, (tick, sent)
    d.s.update(actors=[], pending=None)
    # on board: to the front, the stand there, down to 85, up again, a stand, and then to those left there
    d.s.update(trail=[ledge], trail_full=[True], fight={"ended": 0}, hit_at=0)
    d.reset_walk = lambda: None
    put = lambda sec, tick, q: (d.deck(sec, tick, d.on_platform(q)), asked.clear(), d.aboard(sec, tick, d.on_platform(q), fw))[2]
    assert put(103.0, 12000, (0.8, 1.6, 3.0)) and asked[-1][0] == "front5" and d.s["on_deck"] == 12000 and not d.s["trail"], asked
    assert all(math.dist(a, d.frame(d.on_platform(b))) < 1e-6 for a, b in zip(asked[-1][2], drive.FRONT5))
    front, at85 = drive.FRONT5[-1], drive.DOWN5[-1]
    assert put(103.5, 12100, front) and not asked and d.s["fronts"] == 1
    assert put(104.0, 12100 + drive.QUIET5 - 60, front) and not asked
    d.s["fight"]["ended"] = 12500                                       # (a fight: the stand begins again)
    assert put(104.1, 12100 + drive.QUIET5 + 60, front) and not asked
    assert put(104.2, 12500 + drive.QUIET5, front) and asked[-1][0] == "deck5", asked
    assert all(math.dist(a, d.frame(d.on_platform(b))) < 1e-6 for a, b in zip(asked[-1][2], drive.DOWN5))
    assert put(105.0, 13500, at85) and d.s["in85"] == 13500
    assert put(105.1, 13510, at85) and asked[-1][0] == "front5" and len(asked[-1][2]) == len(drive.DOWN5), asked
    assert put(105.5, 13700, front) and not asked and d.s["fronts"] == 2
    assert put(105.6, 13700 + drive.QUIET5 - 10, front) and not asked
    assert put(106.0, 13700 + drive.QUIET5, front) and asked == ["hunt"], asked
    d.deck(106.05, 14640, d.on_platform((-2.4, 0.0, 4.1)))               # (its roof is a part of it, but no place of the jump's)
    assert d.s["on_deck"] == 12000
    # those on the lower floor called up first: from the slope's head two grenades down it, a shot with none held; back to the
    # front with no fight once one of them sees the unit, and after three calls that brought nobody to volume 85
    said, below = [], lambda *_: d.on_platform((-3.1, 1.2, 1.2))
    head, down = drive.CALL5[-1], d.on_platform((-2.6, 0.0, 2.04))
    d.look_to = lambda *_: said.append("look") and False
    d.s.update(on_deck=20000, in85=None, fronts=1, due=1, front_at=20000, hit_at=0, fight={"ended": 0}, calls=0, called=None,
               call_at=None, lured=None, roof5=None, grenades=(2, 1), actors=[(2, 84, 3, below(), 0, 1.0)])
    assert put(107.0, 20000 + drive.CALL_QUIET5 - 10, front) and not asked
    assert put(107.1, 20000 + drive.CALL_QUIET5, front) and asked[-1][0] == "call5" and len(asked[-1][2]) == len(drive.CALL5), asked
    sent.clear()
    thrown = lambda: sum("left-trigger" in l for lines in sent for l in lines)
    assert put(107.2, 20400, head) and thrown() == 1 and d.s["called"]["throws"] == 1, (sent, d.s["called"])
    assert put(107.3, 20440, head) and thrown() == 1 and put(107.4, 20480, head) and thrown() == 2
    assert put(107.5, 20500, head) and d.s["called"] and put(107.6, 20530, head) and not d.s["called"] and d.s["due"] == 2 and d.s["calls"] == 1
    assert put(107.7, 20540, head) and asked[-1][0] == "front5" and put(107.8, 20700, front) and d.s["fronts"] == 2
    sent.clear()
    d.s["grenades"] = (0, 0)
    assert put(108.0, 21000, front) and asked[-1][0] == "call5" and put(108.1, 21100, head) and not thrown() and \
        any("right-trigger" in l for lines in sent for l in lines), sent
    d.s["actors"] = [(2, 84, 3, below(), 3, 1.0)]
    assert d.lure(21110, d.on_platform(head)) and not d.s["called"] and d.s["due"] == 3 and d.lure(21200, d.on_platform(head))
    assert put(108.2, 21210, front) and d.s["fronts"] == 3
    d.s["fight"]["ended"] = 21300                                       # (they came: that call counts for nothing)
    assert put(108.3, 21600, front) and asked[-1][0] == "call5" and d.s["calls"] == 0, d.s["calls"]
    d.s["calls"] = drive.CALLS5
    assert put(108.4, 21610, front) and not asked and put(108.5, 21300 + drive.QUIET5, front) and asked[-1][0] == "deck5", asked
    d.s["actors"] = []
    assert put(108.6, 23000, front) and asked[-1][0] == "deck5"         # (nobody there: down at once)
    # hurt on the upper floor: to its roof by the lane with the fewer enemies, with no fight; there until the shield is full, and
    # off its front edge again
    hurt = lambda v, t: d.s.update(vit_now=(1, 1, 1.0, v), hit_at=t)
    d.s["actors"] = [(3, 84, 3, d.on_platform((1.0, 1.5, 3.0)), 3, 1.0)]
    for shield, hit, where_, goes in ((0.6, 23990, front, False), (0.3, 23000, front, False), (0.3, 23990, (-2.6, 0.0, 2.0), False),
                                      (0.3, 23990, front, True)):
        hurt(shield, hit)
        d.s.update(roof5=None, roofed=None)
        assert d.refuge(109.0, 24000, d.on_platform(where_)) == goes, (shield, hit, where_)
    assert d.s["roof5"]["side"] == -1 and not d.lure(24001, down) and put(109.1, 24010, front) and asked[-1][0] == "roof5"
    assert math.dist(asked[-1][2][1], d.frame(d.on_platform((0.8, -1.6, 2.96)))) < 1e-6 and d.refuge(109.1, 24010, d.on_platform(front)), asked[-1]
    roof = drive.ROOF5[-1]
    assert put(109.2, 24200, roof) and d.s["roof5"]["there"] == 24200 and not d.refuge(109.3, 24210, d.on_platform(roof))
    assert put(109.4, 24500, roof) and not asked                        # (not full yet: it stays)
    hurt(1.0, 23990)
    assert put(109.5, 24510, roof) and asked[-1][0] == "front5" and len(asked[-1][2]) == len(drive.OFF5), asked
    hurt(0.2, 24580)
    assert not d.refuge(109.6, 24590, d.on_platform(front)) and not d.refuge(109.7, 24700, d.on_platform(front))
    hurt(0.2, 24790)
    assert d.refuge(109.8, 24800, d.on_platform(front)) and not d.refuge(109.9, 25301, d.on_platform(front)) and d.s["roof5"] is None
    d.s.update(vit_now=None, hit_at=0, actors=[], on_deck=12000, in85=13500, fronts=2, due=2, roofed=None)
    # seen on the way down: back up to the front with no fight, 360 ticks at most, and once a stand
    down = d.on_platform((-2.6, 0.0, 2.04))
    d.s.update(lured=None, due=2, actors=[])
    assert not d.lure(14650, down)
    d.s["actors"] = [foe((-4.0, 0.5, 1.2))]
    assert not d.lure(14655, d.on_platform((2.0, 0.0, 2.96))) and d.lure(14660, down) and d.s["due"] == 3 and d.lure(14700, down)
    asked.clear()
    assert d.aboard(106.1, 14700, down, fw) and asked[-1][0] == "front5" and len(asked[-1][2]) == len(drive.DOWN5), asked
    assert not d.lure(15100, down) and put(106.2, 15110, front) and d.s["fronts"] == 3 and d.s["lured"] is None
    d.s["actors"] = []
    d.deck(106.5, 14800, (at85_ := d.on_platform(at85)) and [at85_[0], at85_[1] - 9.0, at85_[2] - 8.0])
    assert d.s["on_deck"] is None and "off the platform again" in logs[-1], logs[-2:]
    assert d.platform(10700, {}, drive.START4)["place"] is None and d.on_platform((0.0, 0.0, 0.0)) is None
    assert not d.aboard(107.0, 10700, ledge, fw)
    # which floor's enemies it fights: its own on board, those on the upper one from the ledge; and none 3 off with nothing to fire
    for on, dz, rounds, dist_, fights in ((1, -1.8, (8, 144), 3.0, False), (1, 0.0, (8, 144), 3.0, True), (None, -1.7, (8, 144), 6.0, True),
                                          (None, -3.7, (8, 144), 5.0, False), (1, 0.0, (0, 0), 3.0, False), (1, 0.0, (0, 0), 1.4, True)):
        df = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
        df.s.update(goal=drive.GOALS5.index("aboard5"), fourth=True, fifth=True, passed=[], team=1, origin=drive.START4, fa=0.0,
                    on_deck=on, vit_now=(1, 1, 1.0, 1.0), rounds=rounds, actors=[(3, 84, 3, (dist_, 0.0, dz), 3, 1.0)])
        df.fight(1.0, 9000, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
        assert bool((df.s.get("fight") or {}).get("on")) == fights, (on, dz, rounds, dist_)
    # from the ledge at those on the upper floor that do not see it too, and a nearly beaten one before a nearer whole one
    for at_, foes_, target in ((ledge, [(3, 84, 3, -1.8, 5.0, 0, 2.0), (4, 87, 3, -1.8, 7.0, 0, 0.5)], 4),
                               (ledge, [(3, 84, 3, -1.8, 5.0, 0, 2.0), (4, 87, 3, -1.8, 7.2, 0, 1.5)], 3),
                               (ledge, [(3, 84, 3, -1.8, 4.0, 0, 2.0), (4, 87, 3, -1.8, 7.0, 0, 0.5)], 3),
                               (ledge, [(3, 84, 3, -1.8, 7.0, 0, 2.0)], 3)):
        df = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
        df.s.update(goal=drive.GOALS5.index("aboard5"), fourth=True, fifth=True, passed=[], team=1, origin=drive.START4, fa=0.0, on_deck=None,
                    vit_now=(1, 1, 1.0, 1.0), rounds=(144, 8),
                    actors=[(n, q, e, (at_[0] + far, at_[1], at_[2] + dz), sight, left) for n, q, e, dz, far, sight, left in foes_])
        df.fight(1.0, 9000, at_, (1.0, 0.0, 0.0))
        assert (df.s.get("fight") or {}).get("target") == target, (foes_, df.s.get("fight"))
        assert df.ambush(at_) and not df.ambush((ledge[0], ledge[1] + 8.0, ledge[2]))
    # its steps end on the floor: the ledge's, and on board the upper one's, wherever it has walked before
    df.s.update(platform={"body": (body[1:4], body[4:7], body[7:10], tuple(a + b for a, b in zip(drive.START4, (1074.5, 629.0, -11.5))))}, trail=[], on_deck=9000)
    for q, way, good in (((4.5, 0.0, 3.0), 1.0, False), ((4.5, 0.0, 3.0), -1.0, True), ((2.0, 0.0, 3.0), 1.0, True), ((-1.2, 0.0, 2.9), -1.0, False),
                         ((-2.4, 0.0, 4.3), 1.0, True), ((2.0, 0.0, 4.9), 1.0, False)):
        a_, b_ = df.on_platform(q), df.on_platform((q[0] + way, q[1], q[2]))
        df.s["trail"] = [a_, b_]
        assert df.footing(a_, math.atan2(b_[1] - a_[1], b_[0] - a_[0])) == good, (q, way)
    df.s["on_deck"] = None
    for way, good in ((0.0, False), (90.0, True), (180.0, True), (-90.0, False)):
        assert df.footing(ledge, math.radians(way)) == good, way
    # (a side step goes twice as far, so none is made within 0.5 of the ledge's rim, nor one that ends at its corner: a run,
    # its shield at 0.91, went over it into the street)
    back = (ledge[0] - 0.5, ledge[1] + 1.1, ledge[2])
    for at_, way, good in ((ledge, 180.0, False), (back, 180.0, True), (back, 0.0, False), (back, -90.0, False), (back, 90.0, True)):
        assert df.footing(at_, math.radians(way), 1.15) == good, (at_, way)
    # one that bursts: known in a run from a kept save, changed for the other one on board, once in 60 ticks, and not back
    for on, weapon, rounds, tick, changes in ((9000, 7, (8, 144), 9100, True), (9000, 7, (8, 144), 9130, False), (9000, 7, (8, 144), 9170, True),
                                              (None, 7, (8, 144), 9300, False), (9000, 5, (144, 8), 9400, False), (9000, 7, (8, 0), 9500, False)):
        df.s.update(on_deck=on, weapon=weapon, blast=7, rounds=rounds)
        assert (df.other_weapon({"at_it": 0}, tick) is not None) == changes, (on, weapon, rounds, tick)
    df.s.update(on_deck=9000, weapon=5, blast=7, rounds=(144, 8))
    assert df.other_weapon({"at_it": 99}, 9600) is None and df.throw({}, 9600, (0.0, 0.0, 0.0), 3.3, (3, 84, 3, (3.3, 0.0, 0.0), 3, 2.0)) is None
    df.s["on_deck"] = None
    assert df.other_weapon({"at_it": 99}, 9600) and df.throw({}, 9600, (0.0, 0.0, 0.0), 3.3, (3, 84, 3, (3.3, 0.0, 0.0), 3, 2.0))
    # those left alone are enemies again after 300 ticks with nobody to go to
    df.s.update(spent={3: (3.0, 0.0, 0.0)})
    for tick in range(9000, 9301, 30):
        assert "spent" in df.s, tick
        df.forget_spent(tick)
    assert "spent" not in df.s
    df.s.update(spent={3: (3.0, 0.0, 0.0)})
    for tick in (9400, 9460, 9600, 9700, 9760):                         # (not over a gap: something else went on between)
        df.forget_spent(tick)
    assert "spent" in df.s
    # (by the level list, its opening scene first: the unit stands 6 from the start then, and its end is no set back)
    logs = []
    d = drive.Driver(lambda lines: None, lambda: "", logs.append, None, drive.parse_opts(["resume=2003"]))
    for k, (tick, place) in enumerate([(t, (166.1, 957.1, -5.4)) for t in range(2, 400, 30)] +
                                      [(t, (167.35, 951.2, -5.43)) for t in range(2, 300, 30)]):
        d.sample(1.0 + 2.0 * k, tick, world(place))
        assert not d.s.get("fifth") or place[0] > 167.0 and tick > 200, (tick, place, logs)
    assert d.s.get("fifth") and not any("set back" in l for l in logs), logs
    for goal in (2003, 2020, 2033):                 # (from a kept save)
        logs = []
        d = drive.Driver(lambda lines: None, lambda: "", logs.append, None, drive.parse_opts(["resume=%d" % goal]))
        for i in range(5):
            d.sample(10.0 + i, 1000 + 30 * i, world((300.0, 950.0, 0.0)))
        assert d.s.get("fifth") and d.goals[d.s["goal"]] == goal and "from a kept save" in "\n".join(logs), logs


@check
def driver_shut_in():
    """A unit that does not come out of a small place goes back to the game's last checkpoint by the pause
    screen, once it was there for PEN_TICKS and when that checkpoint is older; not in a fight or a wait, on a way that
    goes on, in the third level, or a third time before one goal; and nothing is sent while the pause screen is up."""
    drive = load_drive()

    def stay(ticks, step=0.0, **more):
        sent, logs = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.s.update(dict({"fourth": True, "origin": drive.START4, "fa": 0.0, "checkpoint": 900}, **more))
        gone = []
        for i in range(ticks // 30):
            at = (-530.0 + step * i + 3.0 * (i % 3), -460.0, -3.0)
            if d.shut_in(100.0 + i, 1000 + 30 * i, at, d.s.get("goal_", 1050)):
                gone.append(1000 + 30 * i)
        return gone, sent, logs, d
    gone, sent, logs, d = stay(5100)
    assert gone == [1000 + drive.PEN_TICKS] and "back to the checkpoint of tick 900" in logs[-1], (gone, logs)
    assert [l for l in sent[-1] if "tap" in l] == list(drive.BACK_LINES) and d.s["going_back"], sent
    assert len(stay(5 * drive.PEN_TICKS)[0]) == 2, "twice before one goal"
    for why, more in (("a way that goes on", {"step": 0.2}), ("a fight", {"fight": {"on": True}}),
                      ("a wait", {"hold_said": "a door"}), ("the third level", {"fourth": False}),
                      ("a checkpoint made there", {"checkpoint": 1500}), ("none read", {"checkpoint": None}),
                      ("no volume", {"goal_": "waves4"}), ("the way up the core, with its waves", {"goal_": 4035})):
        assert not stay(6000, **more)[0], why
    # while the pause screen is up nothing is sent, and the walk goes on when no set back comes
    logs, sent = [], []
    d = drive.Driver(sent.append, lambda: "", logs.append)
    d.begin4(1.0, 5000, [a + b for a, b in zip(drive.START4, (64.0, 170.0, -5.0))], 1050, "a check")
    at = {drive.VOLUMES: drive.VOLUMES4, drive.FACING: struct.pack("<3f", 1.0, 0.0, 0.0),
          drive.PLACE: struct.pack("<3f", *(a + b for a, b in zip(drive.START4, (64.0, 170.0, -5.0))))}
    d.s.update(lvl=0.5, going_back=50.0)
    sent.clear()
    for sec in (51.0, 56.0, 64.0):
        d.sample(sec, 5100, at)
    assert not sent and d.s["going_back"] == 50.0, (sent, logs)
    d.sample(66.0, 5130, at)
    assert "not set back in 15 s" in "\n".join(logs) and "going_back" not in d.s, logs


@check
def driver_vehicle():
    """A vehicle in the fourth level: one that nobody drives is found in the pool of objects, gone to, taken
    by the action button from beside it and driven along the known road, the goals on the way passed; one that is driven,
    far off, or on its side is left alone; one that a wall holds is backed out, and left if that does not help."""
    drive = load_drive()
    look_read = drive.Look.read
    assert math.dist(drive.ROAD4[-1], (112.0, 957.1, -8.3)) < 1.0 and len(drive.ROAD4) > 100
    for a, b in zip(drive.ROAD4, drive.ROAD4[1:]):
        assert 0.5 < drive.dxy(a, b) < 40.0 and abs(a[2] - b[2]) < 0.75 * drive.dxy(a, b), (a, b)
    o = drive.START4

    def at(q):
        return [a + b for a, b in zip(o, q)]
    n = min(range(len(drive.ROAD4)), key=lambda k: drive.dxy(drive.ROAD4[k], (7.0, 272.7)))
    first = drive.ROAD4[n]                                  # (by the two that squad 98 leaves)
    try:
        w = ToyRide(drive, at((first[0] + 1.0, first[1] - 6.0, first[2])), at((10.5, 273.0, -5.4)))
        w.boxes = [(53, at(drive.ROAD4[n + 6]), 1.5), (55, at(drive.ROAD4[n + 13]), 1.5), (56, at(drive.ROAD4[n + 18]), 2.0)]
        assert w.run(40.0, lambda w: w.seat), w.logs
        assert w.run(120.0, lambda w: w.driver.goals[w.driver.s["goal"]] == 1057), w.logs
        said = "\n".join(w.logs)
        assert "that nobody drives" in said and "in the vehicle, seat 0" in said, said
        assert "goal 1055 done" in said and "goal 1056 done" in said, said
        # set back in its seat, 500 ticks and 7 of the road's places: on along the road from there, not to where it was
        was_, first_ = w.driver.s["ride"]["i"], w.driver.s["ride"]["i"] - 7
        w.tick, w.at, w.speed = w.tick - 500, list(at(drive.ROAD4[first_])), 0.0
        w.run(1.0)
        assert w.seat and w.driver.s["ride"]["i"] <= first_ + 2 < was_, (w.driver.s["ride"], w.logs[-6:])
        # an enemy ahead of it is fired at
        w.driver.actors = lambda *a: w.driver.s.update(actors=[(0, 60, 3, tuple(
            c + 12.0 * v for c, v in zip(w.at, (math.cos(math.radians(w.head)), math.sin(math.radians(w.head)), 0.0))),
            3, 1.0)], team=1)
        w.run(8.0)
        assert w.fired > 60, w.fired
        # to the end of the road, and out there
        w.driver.actors = lambda *a: w.driver.s.update(actors=[])
        assert w.run(600.0, lambda w: not w.seat) and "the road's end" in "\n".join(w.logs), w.logs[-12:]
        assert drive.dxy(w.at, at(drive.ROAD4[-1])) < 8.0, (w.at, w.logs[-5:])
        # from every side of it, either kind: in at the first press or the second
        for kind in drive.RIDES:
            for k in range(8):
                w = ToyRide(drive, at((10.5 + 3.0 * math.cos(k * 0.785), 273.0 + 3.0 * math.sin(k * 0.785), -5.4)),
                            at((10.5, 273.0, -5.4)))
                w.KIND, w.yaw = kind, 45.0 * k
                assert w.run(15.0, lambda w: w.seat), (kind, k, w.logs[-8:])
                assert 1 <= "\n".join(w.logs).count("the action button at the vehicle") <= 2, (kind, k, w.logs)
        # the fifth level's big one, from the level's first step to the end of its road, and not into it again there
        road5 = drive.ROAD5
        for a, b in zip(road5, road5[1:]):
            assert 0.5 < drive.dxy(a, b) < 40.0 and abs(a[2] - b[2]) < 0.75 * drive.dxy(a, b), (a, b)
        w = ToyRide(drive, at((167.4, 951.2, -5.4)), at((169.1, 952.3, -5.1)), goal=2003)
        w.boxes = [(n_, at(min(road5, key=lambda q: drive.dxy(q, drive.HINTS[2000 + n_][-1]))), 3.0) for n_ in (3, 9, 12, 63, 17)]
        assert w.run(30.0, lambda w: w.seat), w.logs[-6:]
        w.driver.actors = lambda *a: w.driver.s.update(actors=[(0, 60, 3, tuple(
            c + 12.0 * v for c, v in zip(w.at, (math.cos(math.radians(w.head)), math.sin(math.radians(w.head)), 0.0))),
            3, 1.0)], team=1)
        w.fired, pulls_ = 0, 0
        for _ in range(100):
            was_ = w.trigger
            w.run(0.1)
            pulls_ += w.trigger and not was_
        assert 3 <= pulls_ <= 9 and w.fired < 150, (pulls_, w.fired)     # (pulled again and again, and never held)
        w.driver.actors = lambda *a: w.driver.s.update(actors=[])
        assert w.run(400.0, lambda w: not w.seat) and "the road's end" in "\n".join(w.logs), w.logs[-8:]
        assert drive.dxy(w.at, at(road5[-1])) < 8.0 and w.driver.goals[w.driver.s["goal"]] == 2113, (w.at, w.driver.s["goal"])
        w.run(10.0)
        assert not w.seat, w.logs[-6:]
        # the ones left alone
        for more, place in (({"taken": True}, (10.5, 273.0, -5.4)), ({}, (10.5, 300.0, -5.4)), ({}, (10.5, 273.0, -1.0)),
                            ({"opts": ("ride=0",)}, (10.5, 273.0, -5.4)), ({"goal": 1041}, (10.5, 273.0, -5.4)),
                            ({"flags": (4, 0)}, (10.5, 273.0, -5.4)), ({"flags": (0, 0x1000)}, (10.5, 273.0, -5.4))):
            w = ToyRide(drive, at((8.0, 266.7, -5.4)), at(place), **more)
            w.run(12.0)
            assert not w.seat and "to the vehicle" not in "\n".join(w.logs), (more, place, w.logs)
            assert ("not to be entered: kind 2" in "\n".join(w.logs)) == ("flags" in more), (more, w.logs)
        # thrown out of it as it goes over: turned back up by the button beside it, and on in it
        w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)))
        w.seat = 1
        w.run(3.0)
        w.up = -0.2
        assert w.run(1.0, lambda w: not w.seat), w.logs[-4:]
        w.up, w.speed = 0.1, 0.0
        assert w.run(20.0, lambda w: w.seat) and w.up > 0.9, w.logs[-8:]
        assert "\n".join(w.logs).count("to turn it back up") == 1, w.logs[-8:]
        # a crate beside the road's middle holds it, and it goes round that on the road's side
        a_, b_ = at(drive.ROAD4[n + 2]), at(drive.ROAD4[n + 3])
        side_ = math.atan2(b_[1] - a_[1], b_[0] - a_[0]) + math.pi / 2.0
        for off_ in (0.6, -0.6):
            crate = ((a_[0] + b_[0]) / 2.0 + off_ * math.cos(side_), (a_[1] + b_[1]) / 2.0 + off_ * math.sin(side_))
            w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)),
                        wall=lambda p: math.dist(p, crate) < 1.6)
            assert w.run(40.0, lambda w: w.seat), w.logs
            assert w.run(90.0, lambda w: drive.dxy(w.at, at(drive.ROAD4[n + 4])) < 4.0) and w.seat, (off_, w.logs[-8:])
            bumps_ = w.driver.s["ride"].get("bumps")
            assert bumps_ and bumps_[0]["n"] <= 3, bumps_
        # a big one that somebody drives stands across the road: round it, with no touch
        big = tuple(c + e for c, e in zip(a_, (0.8 * math.cos(side_), 0.8 * math.sin(side_), 0.0)))
        w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)), other=(6, big),
                    wall=lambda p: math.dist(p, big[:2]) < 3.0)
        assert w.run(40.0, lambda w: w.seat), w.logs
        assert w.run(90.0, lambda w: drive.dxy(w.at, at(drive.ROAD4[n + 4])) < 4.0) and w.seat, w.logs[-8:]
        assert not w.driver.s["ride"].get("bumps") and "another vehicle, kind 6" in "\n".join(w.logs), w.logs[-8:]
        # one left behind on the road, farther than it looks for one: back along the road for it, once
        w = ToyRide(drive, at(drive.ROAD4[n + 3]), at(drive.ROAD4[n]))
        far_ = sum(drive.dxy(drive.ROAD4[k - 1], drive.ROAD4[k]) for k in range(n + 1, n + 4))
        assert w.driver.o["ride_near"] < far_ < drive.RIDE_BACK, far_
        assert w.run(60.0, lambda w: w.seat), w.logs[-8:]
        assert "back along the road for the vehicle of kind 2" in "\n".join(w.logs), w.logs
        w.run(1.0)
        assert len(w.driver.s["ridden"]) == 1, w.logs[-4:]
        # one that stands still well beside the road is not steered round: the road is planned past it
        beside_ = tuple(c + 4.5 * e for c, e in zip(a_, (math.cos(side_), math.sin(side_), 0.0)))
        # in the seat of one on wheels that points back down the road: it is driven round, not stood in
        w = ToyRide(drive, at(drive.ROAD4[n]), at(drive.ROAD4[n]))
        w.seat, w.spot = 1, False
        w.head = w.yaw = math.degrees(math.atan2(drive.ROAD4[n - 1][1] - drive.ROAD4[n][1], drive.ROAD4[n - 1][0] - drive.ROAD4[n][0]))
        w.run(20.0)
        assert w.seat and drive.dxy(w.at, at(drive.ROAD4[n])) > 5.0 and w.driver.s["ride"]["i"] > n, (w.at, w.logs[-6:])
        w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)), other=(3, beside_))
        assert w.run(40.0, lambda w: w.seat), w.logs
        while drive.dxy(w.at, a_) > 3.0 and w.t < 200.0:
            w.run(0.2)
        assert w.seat and not w.driver.s["ride"]["others"], w.driver.s["ride"]
        # the last volume, with the gap before it: the vehicle is stopped and left before it, and the rest is walked
        last_ = min(range(len(drive.ROAD4)), key=lambda k: drive.dxy(drive.ROAD4[k], (22.0, 921.5)))
        w = ToyRide(drive, at(drive.ROAD4[last_ - 2]), at(drive.ROAD4[last_ - 2]), goal=1065)
        w.seat = 1
        assert w.run(60.0, lambda w: not w.seat), w.logs[-5:]
        assert drive.LAST_GAP < w.driver.frame(w.pos)[1] < 933.0, w.logs[-5:]
        w.run(10.0)
        said = "\n".join(w.logs)
        assert not w.seat and said.count("the rest is walked") == 1 and "to the vehicle" not in said, w.logs[-9:]
        assert "on foot before the last volume" in said and "back along the trail" not in said, w.logs[-9:]
        assert drive.RUSH[1065] > drive.dxy(drive.ROAD4[last_], (119.4, 955.6)), "a run from there on, when both are dry"
        w.pos = at((112.0, 957.1, -8.3))
        w.boxes = [(65, w.pos, 3.0)]
        w.run(3.0)
        assert w.driver.goals[w.driver.s["goal"]] == "end4", w.logs[-5:]
        reads_, w.reads = w.reads, lambda: dict(reads_(), **{drive.VOLUMES: 117})
        w.run(2.0)
        assert "after the fourth level: volumes 117" in "\n".join(w.logs), w.logs[-5:]
        # a seat that is no driver's, or in another level: out of it by the action button, and it is walked on from there
        for no, fourth in ((3, True), (0, False)):
            w = ToyRide(drive, at((9.0, 272.0, -5.4)), at((10.5, 273.0, -5.4)))
            w.seat, w.place_no, w.driver.s["fourth"] = 1, no, fourth
            w.driver.s["take"], w.driver.o["ride"] = {"t0": 5000}, 0
            assert w.run(8.0, lambda w: not w.seat), (no, w.logs)
            w.run(8.0)
            assert not w.seat and "take" not in w.driver.s and len(w.driver.s["seat_bad"]) == 1, (no, w.logs)
            assert "not to be driven" in "\n".join(w.logs) and "out of the seat" in "\n".join(w.logs), (no, w.logs)
        # a wall across the road holds it: back, again and again, then out of it and on by foot
        far = at(drive.ROAD4[n + 4])
        w = ToyRide(drive, at((8.0, 266.7, -5.4)), at((10.5, 273.0, -5.4)), wall=lambda p: p[1] > far[1])
        assert w.run(40.0, lambda w: w.seat) and w.run(200.0, lambda w: not w.seat), w.logs
        assert "held too long" in "\n".join(w.logs), w.logs
        w.run(20.0)
        assert not w.seat, w.logs[-5:]                      # (not back into it at once)
    finally:
        drive.Look.read = look_read


@check
def driver_menus_by_their_screens():
    """The menus of a driven run: the script's presses that a menu's comment names are left out of its copy, and
    the driver makes each once its screen is up, the focus moved to the row wanted first, whatever row the list opens on."""
    drive = load_drive()
    for name, way in run.MENU_SCRIPTS.items():
        text = open(os.path.join(ROOT, "port", "play", "scripts", name + ".txt"), encoding="ascii").read()
        cut, n = run.menu_cut(text)
        assert n >= 5 and cut.count("\n") == text.count("\n") and way in drive.MENU_WAYS, name
        for a, b in zip(text.split("\n"), cut.split("\n")):
            assert a == b or b == "# by its screen: " + a and re.match(r"\d|screen:|maybe:", a), (name, a, b)
        assert not any(re.match(r"[^#\s]\S* +(press|tap|focus) .*(screen|menu|profile|options|level|difficulty|spare)", l)
                       for l in cut.split("\n")), name
    assert run.menu_cut("+4 tap a-button  # main menu\n5 stick left 0 1 # spare\n") == (
        "+4 tap a-button  # main menu\n5 stick left 0 1 # spare\n", 0)
    for asked, menus in (([], "menus=new:heroic"), (["--menus", "timed"], None), (["--drive-opt", "menus=levels"], "menus=levels")):
        code, text = capture(["--script", "campaign", "--name", "m", "--out", os.path.join(scratch(), "menus-dry"), "--drive",
                              "--difficulty", "heroic", "--dry-run"] + asked)
        opts = json.loads(line(text, "settings: "))["drive"]["opts"]
        assert code == 0 and [o for o in opts if o.startswith("menus=")] == ([menus] if menus else []), (asked, opts)
    for bad in ("menus=other", "menus=new:hard", "menus=:easy"):
        try:
            drive.parse_opts([bad])
            raise AssertionError("taken: %s" % bad)
        except ValueError:
            pass
    assert drive.parse_opts(["menus=saved"])["menus"] == "saved" and drive.parse_opts([])["menus"] == ""

    class Menus(object):
        """Made-up menus: a press on a screen's wanted row leads to the next one; a press on another row, or on a screen
        that is not up yet, is kept in wrong."""

        def __init__(self, way, screens):
            self.sent, self.logs, self.wrong, self.screens, self.at = [], [], [], screens, 0
            self.d = drive.Driver(self.take, lambda: "", self.logs.append, opts=drive.parse_opts(["menus=" + way]))
            self.d.memory = self.memory
            self.row, self.up, self.sec = screens[0][1], 5.0, 0.0

        def take(self, lines):
            for l in lines:
                if " tap " not in l:
                    continue
                button, (screen, _, want, rows, press) = l.split()[-1], self.screens[self.at]
                self.sent.append((screen, button))
                if self.sec < self.up:
                    self.wrong.append((self.sec, l))
                elif button.startswith("dpad-"):
                    self.row = (self.row + (1 if button == "dpad-down" else -1)) % rows
                elif button != press or want is not None and self.row != want:
                    self.wrong.append((self.sec, l, self.row))
                else:
                    self.at, self.up = self.at + 1, self.sec + 9.0
                    if self.at < len(self.screens):
                        self.row = self.screens[self.at][1]

        def memory(self, address, size):
            # (the focused widget is a text whose parent is the list's item)
            if address == 0x1000:
                return struct.pack("<29I", *[5 if i == 1 else 0x2000 if i == 4 else 0 for i in range(29)])
            assert address == 0x2000 and size == 0x74
            return struct.pack("<29I", *[2 if i == 1 else 0x70000 + self.row if i == 28 else 0 for i in range(29)])

        def play(self, seconds):
            while self.sec < seconds and not self.d.s.get("menus_done"):
                self.sec += 0.25
                over = self.at >= len(self.screens)
                reads = {drive.GAME_STATE: drive.CAMPAIGN_STATE if over and self.sec > self.up else drive.MENU_STATE}
                if not over and self.sec >= self.up:
                    reads[drive.MENU_READS[8]], reads[drive.MENU_READS[9]] = self.screens[self.at][0], 0x1000
                self.d.sample(self.sec, int(30 * self.sec), reads)

    A, START = "a-button", "start-button"
    new = [(0x9, 0, None, 1, START), (0xa, 1, 0, 3, A), (0xa7, 0, None, 1, START), (0x6, 3, 0, 5, A), (0xda, 0, 0, 2, A),
           (0xb, 0, None, 9, A), (0xc, 1, 0, 4, A)]
    m = Menus("new:easy", new)
    m.play(200.0)
    assert m.d.s.get("menus_done") and not m.wrong, (m.wrong, m.logs)
    assert [b for s, b in m.sent if s == 0x6] == ["dpad-up"] * 3 + [A] and [b for s, b in m.sent if s == 0xc] == ["dpad-up", A]
    assert any("the campaign is on after 7 presses" in l for l in m.logs)
    m = Menus("saved", [new[0], (0xa, 0, 1, 2, A), (0x6, 0, 0, 5, A), (0xda, 0, 0, 2, A)])
    m.play(200.0)
    assert m.d.s.get("menus_done") and not m.wrong and [b for s, b in m.sent if s == 0xa] == ["dpad-down", A]
    # a press on the kept profile that made a new one: its name keyboard gets B, which leads to the title, and the list then stays up longer
    B, kept = "b-button", (0xa, 1, 1, 2, A)
    for way, after in (("saved", [(0x6, 0, 0, 5, A), (0xda, 0, 0, 2, A)]), ("levels:easy", [(0x6, 0, 0, 5, A), (0xda, 0, 1, 2, A), new[5]])):
        m = Menus(way, [new[0], kept, (0xa7, 0, None, 1, B), new[0], kept] + after)
        m.play(200.0)
        assert m.d.s.get("menus_done") and not m.wrong and m.sent[1:5] == [(0xa, A), (0xa7, B), (0x9, START), (0xa, A)], m.sent
        pressed = [float(l.split()[1]) for l in m.logs if "screen 0xa," in l or "screen 0xa7," in l]
        assert len(pressed) == 3 and pressed[2] - pressed[1] >= 9.0 + drive.MENU_LATE and sum(", back:" in l for l in m.logs) == 1, m.logs
    m = Menus("levels:legendary", [new[0], (0xa, 1, 1, 2, A), new[3], (0xda, 0, 1, 2, A), (0xb, 4, None, 9, A), (0xc, 1, 3, 4, A)])
    m.play(200.0)
    assert m.d.s.get("menus_done") and not m.wrong and [b for s, b in m.sent if s == 0xc] == ["dpad-down"] * 2 + [A]
    # a press the game did not take is made again, not sooner than MENU_AGAIN; no option, no press
    m = Menus("new", [(0x6, 0, 1, 5, A)])
    m.play(5.0 + drive.MENU_SHOWN + drive.MENU_AGAIN + 1.0)
    assert [b for _, b in m.sent] == [A, A] and any("again (2)" in l for l in m.logs)
    m = Menus("new", new[:1])
    m.d.o["menus"] = ""
    m.play(60.0)
    assert not m.sent

    class Slow(Menus):
        """The same menus at so many seconds a frame: a frame takes one press from the lines sent, says that it is made,
        and only the frame after it shows what came of it."""

        def __init__(self, way, screens, frame):
            Menus.__init__(self, way, screens)
            self.lines, self.queue, self.frame, self.next, self.tick, self.shown, self.most = 0, [], frame, frame, 0, None, 0
            self.d.send_lines = self.queued
            self.d.made_line = 0

        def queued(self, lines):
            for l in lines:
                self.lines += 1
                self.queue.append((self.lines, l))
            self.most = max(self.most, sum(" tap " in l for _, l in self.queue))
            return self.lines

        def play(self, seconds):
            while self.sec < seconds and not self.d.s.get("menus_done"):
                self.sec += 1.0
                while self.next <= self.sec:
                    over = self.at >= len(self.screens)
                    self.shown = None if self.next < self.up else (over, None if over else self.screens[self.at][0], self.row)
                    while self.queue:
                        n, l = self.queue.pop(0)
                        self.d.made_line = n
                        if " tap " in l:
                            now, self.sec = self.sec, self.next
                            if not over:
                                self.take([l])
                            self.sec = now
                            break
                    self.next, self.tick = self.next + self.frame, self.tick + 12
                over, screen, row = self.shown or (False, None, None)
                reads = {drive.GAME_STATE: drive.CAMPAIGN_STATE if over else drive.MENU_STATE}
                if screen is not None:
                    reads[drive.MENU_READS[8]], reads[drive.MENU_READS[9]] = screen, 0x1000
                now, self.row = self.row, row if screen is not None else self.row
                self.d.sample(self.sec, 300 + self.tick, reads)
                self.row = now
    # frames of 2.6 s: one press waits at a time, and none lands on a screen it was not meant for
    for frame in (0.5, 2.6, 6.0):
        for way, screens in (("new:easy", new), ("saved", [new[0], (0xa, 0, 1, 3, A), (0x6, 0, 0, 5, A), (0xda, 0, 0, 2, A)])):
            m = Slow(way, screens, frame)
            m.play(900.0)
            assert m.d.s.get("menus_done") and not m.wrong and m.most == 1, (frame, way, m.most, m.wrong, m.sent)
    m = Slow("saved", [new[0], (0xa, 0, 1, 3, A)], 2.6)
    m.d.menu_taken = lambda *a: True
    m.play(120.0)
    assert m.most > 1, "without the wait the taps pile up"
    # a press the runtime never reports is given up after MENU_LOST
    m = Slow("new", [(0x6, 0, 1, 5, A)], 1e9)
    m.shown = (False, 0x6, 0)
    m.play(drive.MENU_LOST + 30.0)
    assert [b for _, b in m.queue] == ["+0 tap a-button"] * 2, m.queue


@check
def driver_menus_for_two():
    """The way to a campaign for two on made-up screens: the second gamepad's own presses, the lobby switched to the campaign before
    its difficulty and its start, whichever press gets lost, at a slow frame rate too, and no press on a screen it is not meant for."""
    drive = load_drive()
    TITLE, LIST, KEYS, MAIN, SIGN, EDIT, LOBBY, SETUP, HARD, ASKS, LEVELS = 0x9, 0xa, 0xa7, 0x6, 0x1e, 0x26, 0xe, 0x17, 0xc, 0x7, 0xb

    class Two(object):
        def __init__(self, way, lose=(), frame=0.0, made=False, asks=False, more=()):
            self.asks, self.order, self.way = asks, 0, way
            self.d = drive.Driver(self.take, lambda: "", self.log, opts=drive.parse_opts(["menus=" + way] + list(more)))
            self.d.memory, self.logs, self.wrong, self.sent, self.n = self.memory, [], [], [], 0
            self.lose, self.frame, self.made, self.waits, self.lines = lose, frame, made, [], 0
            self.screen, self.row, self.who, self.sec, self.up = TITLE, None, 1, 0.0, 0.0
            self.players, self.campaign, self.level, self.on = set(), False, 1, None

        def log(self, text):
            self.logs.append(text)

        def take(self, lines):
            for l in lines:
                if " tap " in l:
                    self.waits.append((self.sec + self.frame, self.lines + 1, l))
                self.lines += 1
            return self.lines

        def to(self, screen, row=None, who=None):
            self.screen, self.row, self.who, self.up = screen, row, who or 1, self.sec + 0.4

        def press(self, l):
            pad, button, s = 2 if " pad 2 " in l else 1, l.split()[-1], self.screen
            self.n += 1
            self.sent.append((s, pad, button))
            if self.n in self.lose:
                return
            if self.sec < self.up:
                self.wrong.append((l, "too early", s))
            elif button in ("dpad-up", "dpad-down") and self.row is not None and pad == self.who and s != LOBBY:
                self.row = (self.row + (1 if button == "dpad-down" else -1)) % (6 if s == MAIN else 13 if s == LEVELS else 4)
            elif s == LOBBY and button in ("dpad-left", "dpad-right") and pad == 1:
                self.row = 1 - self.row
            elif (s, button) == (TITLE, "start-button"):
                self.to(LIST, 0)
            elif s == LIST and button == "a-button" and pad == self.who and self.row == 0:
                self.to(KEYS, None, pad)
            elif s == LIST and button == "a-button" and pad == self.who and self.row == 1 and "kept" in self.way:
                self.players.add(pad)
                self.to(MAIN, 0) if pad == 1 else self.to(SIGN)
            elif s == KEYS and button == "start-button" and pad == self.who:
                self.players.add(pad)
                self.to(EDIT, 0, 2) if pad == 2 else self.to(ASKS, 0) if self.asks else self.to(MAIN, 0)
            elif (s, button, pad) == (ASKS, "a-button", 1):         # (a question on the way: a dialog, or the online sign-in)
                self.to(MAIN, 0)
            elif (s, button, self.row) == (MAIN, "a-button", 2):
                self.to(SIGN)
            elif (s, button, pad) == (SIGN, "a-button", 2) and 2 not in self.players:
                self.to(LIST, 0, 2)
            elif (s, button, pad) == (EDIT, "b-button", 2):
                self.to(SIGN)
            elif (s, button, pad) == (SIGN, "a-button", 1) and 2 in self.players:
                self.to(LOBBY, 0)
            elif (s, button, self.row, pad) == (LOBBY, "a-button", 1, 1):
                self.to(SETUP, 0)
            elif (s, button, self.row) == (SETUP, "a-button", 3) and not self.campaign:
                self.campaign = True
                self.to(LOBBY, 1)
            elif (s, button, self.row) == (SETUP, "a-button", 0) and self.campaign:
                self.to(LEVELS, 2)
            elif (s, button) == (LEVELS, "a-button"):
                self.order = self.row
                self.to(LOBBY, 1)
            elif (s, button, self.row) == (SETUP, "a-button", 1) and self.campaign:
                self.to(HARD, 1)
            elif (s, button) == (HARD, "a-button"):
                self.level = self.row
                self.to(LOBBY, 1)
            elif (s, button, self.row, pad) == (LOBBY, "a-button", 0, 1) and self.campaign and self.on is None:
                self.on = self.sec + 11.0
            else:
                self.wrong.append((l, "row %s" % self.row, s))

        def memory(self, widget, size):
            # (a list's row is an item, type 2; the lobby's two entries are not)
            lobby = widget >= 0x2000
            return struct.pack("<2I", 0, 3 if lobby else 2) + bytes(8) + struct.pack("<I", 0) + bytes(0x70 - 0x14) + struct.pack("<I", 0 if lobby else widget - 0x1000)

        def play(self, most=400.0):
            while self.sec < most and not self.d.s.get("menus_done"):
                self.sec += 0.25
                for at, n, l in [w for w in self.waits if w[0] <= self.sec]:
                    self.press(l)
                    self.made_to = n
                self.waits = [w for w in self.waits if w[0] > self.sec]
                if self.made:
                    self.d.made_line = getattr(self, "made_to", 0)
                on = self.on is not None and self.sec >= self.on
                focus = 0 if self.row is None else (0x2000 if self.screen == LOBBY else 0x1000) + self.row
                reads = {drive.GAME_STATE: drive.CAMPAIGN_STATE if on else drive.MENU_STATE}
                if not on:
                    reads.update({drive.MENU_READS[8]: self.screen, drive.MENU_READS[9]: focus})
                self.d.menus(self.sec, 300 + int(self.sec * 30), reads)
            return self
    count = None
    for way, level in (("shared", 1), ("shared:easy", 0), ("shared:legendary", 3)):
        m = Two(way).play()
        assert m.d.s.get("menus_done") and not m.wrong and m.level == level and m.players == {1, 2}, (way, m.wrong, m.sent, m.level)
        assert sum(1 for s, pad, _ in m.sent if pad == 2) == 4, m.sent
        count = len(m.sent)
        assert m.sec < 60.0, m.sec
    for lost in range(1, count + 1):        # (each press lost once: it is made again)
        m = Two("shared:legendary", lose=(lost,)).play()
        assert m.d.s.get("menus_done") and not m.wrong and m.level == 3, (lost, m.wrong, m.sent[-6:], m.level)
    # another level than the first, by the lobby's own list: the one of the goal the run is to begin with
    for goal, order, way in ((1079, 1, "shared:easy"), (drive.GOALS7[0], 4, "shared"), (6011, 6, "shared:easy"), ("down10a", 7, "shared"), (12048, 12, "shared:easy")):
        m = Two(way, more=["resume=%s" % goal]).play()
        assert m.d.s.get("menus_done") and not m.wrong and m.order == order and m.level == (0 if "easy" in way else 1), (goal, m.order, m.wrong, m.sent)
        many = len(m.sent)
    for lost in range(10, many + 1):
        m = Two("shared:easy", lose=(lost,), more=["resume=12048"]).play()
        assert m.d.s.get("menus_done") and not m.wrong and (m.order, m.level) == (12, 0), (lost, m.order, m.wrong, m.sent[-8:])
    # two kept profiles: each the list's second row, no name keyboard, none of the new profile's screens
    for more, order in (([], 0), (["resume=6011"], 6)):
        m = Two("shared-kept:easy", more=more).play()
        assert m.d.s.get("menus_done") and not m.wrong and (m.order, m.level) == (order, 0) and m.players == {1, 2}, (m.wrong, m.sent)
        assert not {KEYS, EDIT} & {s for s, _, _ in m.sent}, m.sent
        for lost in range(1, len(m.sent) + 1):
            again = Two("shared-kept:easy", lose=(lost,), more=more).play()
            assert again.d.s.get("menus_done") and not again.wrong and again.order == order, (lost, again.wrong, again.sent[-6:])
    assert [drive.shared_row(g) for g in (-1, 28, 5008, "over15")] == [None, 0, 5, 12]
    m = Two("shared:easy", lose=(4,), asks=True).play()      # (its first press lost)
    assert m.d.s.get("menus_done") and not m.wrong and m.level == 0 and [s for s, _, _ in m.sent].count(ASKS) == 2, (m.wrong, m.sent)
    m = Two("shared:easy", frame=2.6, made=True).play()
    assert m.d.s.get("menus_done") and not m.wrong and m.level == 0, (m.wrong, m.sent)


@check
def driver_third_level_begins_on_few_looks():
    """The third level's play begins after its opening scene however seldom the driver looks: by a tick that has gone back, or, where the
    looks are too far apart for that, once the A button was pressed and no scene has played for some seconds; never in the scene."""
    drive = load_drive()

    def begins(looks, menus="shared"):
        """The first look, a second apart each, after which the play is on. looks: (tick, whether a scene plays)."""
        logs, sent = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append, opts=drive.parse_opts(["menus=" + menus]))
        d.memory, d.s["menus_done"] = lambda address, size: None, True
        d.play = lambda *more: None
        for n, (tick, scene) in enumerate(looks):
            d.sample(100.0 + n, tick, {drive.VOLUMES: drive.VOLUMES3, drive.PLACE: struct.pack("<3f", 60.5, -9.2, 7.0), drive.SCENE: 0x100 if scene else 0,
                                       drive.FACING: struct.pack("<3f", 1.0, 0.0, 0.0), drive.GAME_STATE: drive.CAMPAIGN_STATE})
            if "play" in d.s:
                return n, [l for lines in sent for l in lines if "a-button" in l]
        return None, [l for lines in sent for l in lines if "a-button" in l]
    # (seen to go back)
    n, pressed = begins([(10, True), (70, True), (95, True), (130, True), (20, False)])
    assert n == 4 and len(pressed) == 1, (n, pressed)
    # (gone back unseen: from 70 to 40, or looked at first when it was past 70 again)
    for rest in ([40 + 30 * k for k in range(12)], [80 + 30 * k for k in range(12)]):
        n, pressed = begins([(10, True), (40, True), (70, True)] + [(t, False) for t in rest])
        assert n is not None and 2 + drive.SCENE_OVER <= n <= 3 + drive.SCENE_OVER and pressed, (n, pressed)
    # (the scene that goes on, a gap of two seconds in it, and a level that stands before its scene and has not had the button yet)
    assert begins([(10 + 30 * k, True) for k in range(40)])[0] is None
    assert begins([(10 + 30 * k, k % 12 not in (5, 6)) for k in range(40)])[0] is None
    assert begins([(5 + k, False) for k in range(12)])[0] is None


@check
def second_player_walks_after_the_first():
    """second.py on a made-up floor: the second player goes round a wall by the way the first one went, waits near the first and in a
    scene, hops where it is held, takes no notice of a set back, and is told of when it falls, comes back or is put somewhere."""
    import second

    def world(steps, first, wall=lambda a, b: False, plays=lambda t: True, own=(0.0, 0.0, 0.0), faces=(0.0, 1.0, 0.0), ticks=lambda t: t, **more):
        sent, logs, at, stick, seen = [], [], own, (0.0, 0.0), []
        two = second.Second(sent.append, logs.append)
        for t in range(0, steps, 4):
            own_ = own if callable(own) else None
            at = own_(t, at) if own_ else at
            reads = {second.INDEX: 0xffffffff - (1 << 32) if at is None else 0x12340005, second.PLACE: at and struct.pack("<3f", *at), second.FACING: struct.pack("<3f", *faces)}
            del sent[:]
            two.look(t / 30.0, ticks(t), reads, first(t), plays(t), **more)
            for l in [l for lines in sent for l in lines]:
                w = l.split()
                assert w[1:3] == ["pad", "2"], l            # (never a line for the first player's gamepad)
                if w[3] == "stick":
                    stick = float(w[5]), float(w[6])
                else:
                    seen.append((t, l))
            if at is not None and not own_:
                dx, dy = faces[1] * stick[0] + faces[0] * stick[1], -faces[0] * stick[0] + faces[1] * stick[1]
                to = (at[0] + 0.26 * dx, at[1] + 0.26 * dy, 0.0)
                # (what stops it lets it slide along, as the game does)
                at = next((q for q in (to, (to[0], at[1], 0.0), (at[0], to[1], 0.0)) if not wall(at, q)), at)
            two.path = getattr(two, "path", []) + [at]
        return two, logs, seen, stick
    # (a wall at x 6 up to y 8: the first player's way goes round its end)
    go = lambda t: (min(0.06 * t, 5.0), 0.0, 0.0) if t < 100 else (5.0, min(0.06 * (t - 100), 10.0), 0.0) if t < 280 else (min(5.0 + 0.06 * (t - 280), 12.0), 10.0, 0.0)
    wall = lambda a, b: (a[0] < 6.0) != (b[0] < 6.0) and b[1] < 8.0
    for faces in ((0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (-0.6, -0.8, 0.1)):
        two, logs, seen, stick = world(1200, go, wall, faces=faces)
        assert math.dist(two.own, (12.0, 10.0, 0.0)) < second.CLOSE and stick == (0.0, 0.0) and not seen, (faces, two.own, stick, seen)
        assert two.falls == two.puts == 0, two.words()
    # a ramp that turns back over its own foot: up by its far end, not straight at the place overhead
    up = lambda x, y: 0.06 * x if y < 0.25 else 0.5 + 0.06 * (8.0 - max(x, 0.0))
    path = [(0.5 * k, 0.0) for k in range(17)] + [(8.0 - 0.5 * k, 0.4) for k in range(27)]
    two, sent = second.Second(lambda lines: sent.extend(lines), lambda text: None), []
    for x, y in path:
        two.look(0.0, 100, {second.INDEX: 5, second.PLACE: struct.pack("<3f", 0.0, 0.0, 0.0), second.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)}, (x, y, up(x, y)))
    assert len(two.trail) >= 15 and two.trail[0][2] < 0.1 and sent[-1] == "+0 pad 2 stick left 0.00 1.00", (two.trail[:3], sent[-2:])
    # fallen off a ramp onto the floor below: not after the places overhead, but on where the trail comes down to that floor
    two = second.Second(lambda lines: None, lambda text: None)
    ramp = [(0.0, 1.0 * k, -0.3 * k) for k in range(11)] + [(1.0 * k, 10.0, -3.0) for k in range(1, 6)]
    for k in range(200):
        two.look(k * 0.13, 4 * k, {second.INDEX: 5, second.PLACE: struct.pack("<3f", 1.0, 2.0, -3.0), second.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)}, ramp[min(k, 15)])
        if k == 20:
            assert two.trail[0] == ramp[0], two.trail
    assert abs(two.trail[0][2] + 3.0) < second.LEVEL and two.trail[0][1] >= 9.0, two.trail
    # a scene: the stick let go, and on afterwards; a curb that holds it: a hop, and another only later
    two, _, _, stick = world(600, lambda t: (20.0, 0.0, 0.0), plays=lambda t: t < 60)
    assert stick == (0.0, 0.0) and 1.0 < two.own[0] < 6.0, two.own
    two, _, seen, _ = world(400, lambda t: (20.0, 0.0, 0.0), wall=lambda a, b: b[0] > 3.0)
    assert 2 <= len(seen) <= 6 and all("tap a-button" in l for _, l in seen) and min(b[0] - a[0] for a, b in zip(seen, seen[1:])) > second.HOP, seen
    # near one that goes on it keeps its distance, and comes right up to one that stands: some of the levels' scripts wait for both in a volume
    for ends, least, most in ((400, 0.0, second.CLOSE), (10000, 1.8, second.NEAR + 0.6)):
        two, _, _, stick = world(600, lambda t: (0.03 * min(t, ends), 0.0, 0.0))
        assert least <= math.dist(two.own, two.first) <= most and (stick == (0.0, 0.0) or ends > 600), (ends, two.own, two.first, stick)
    two, _, _, stick = world(600, lambda t: (min(0.03 * t, 12.0), 0.0, 0.0), close=False)
    assert 1.8 <= math.dist(two.own, two.first) <= second.NEAR + 0.6 and stick == (0.0, 0.0), "in the way of one that searches"
    # (and out of its way where it had come right up to it before, with a wall behind it too)
    for wall in (lambda a, b: False, lambda a, b: b[0] < -0.5):
        two, _, _, stick = world(600, lambda t: (0.6, 0.0, 0.0), wall=wall, close=False)
        assert second.ROOM <= math.dist(two.own, two.first) <= second.NEAR and stick == (0.0, 0.0), (two.own, stick)
    # a post in the straight line, which no hop gets it over: round it by steps to the sides, whichever side it is wider on
    for low, high in ((-0.4, 2.0), (-2.0, 0.4)):
        post = lambda a, b: 3.0 < b[0] < 3.6 and low < b[1] < high
        two, logs, _, _ = world(1200, lambda t: (min(0.066 * t, 12.0), 0.0, 0.0), wall=post)
        assert math.dist(two.own, (12.0, 0.0, 0.0)) < second.NEAR + 0.5, (low, two.own, logs)
    # and a place of the trail that nobody gets to (the first one was thrown there): left out after a while, and told
    odd = lambda t: (0.066 * t, 0.0, 0.0) if t < 60 else (4.0, 4.0, 0.0) if t < 72 else (min(6.0 + 0.066 * (t - 72), 12.0), 0.0, 0.0)
    pen = lambda a, b: math.dist(b[:2], (4.0, 4.0)) < 1.5
    two, logs, _, _ = world(1800, odd, wall=pen)
    assert math.dist(two.own, (12.0, 0.0, 0.0)) < second.NEAR + 0.5 and any("next places" in l for l in logs), (two.own, logs)
    # a fall, the return beside the first, and a script that puts it on ahead: told, and counted
    def fate(t, at):
        return None if 100 <= t < 220 else (0.0, 0.0, 0.0) if t < 100 else (29.0, 0.0, 0.0) if t < 400 else (60.0, 0.0, 0.0)
    two, logs, _, _ = world(600, lambda t: (30.0, 0.0, 0.0) if t < 400 else (61.0, 0.0, 0.0), own=fate)
    text = "\n".join(logs)
    assert (two.falls, two.puts) == (1, 1) and "no unit (1 so far)" in text and "has a unit, 120 ticks after it had none, 1.0 from the first" in text and \
        "was put 31 away, 1.0 from the first" in text, (two.words(), logs)
    # the level set back: what was walked before is no trail any more, and nothing is read as a fall
    two, logs, _, _ = world(600, lambda t: (0.05 * (t % 300), 0.0, 0.0), ticks=lambda t: 1000 + t % 300)
    assert two.falls == 0 and len(two.trail) < 40, (two.words(), len(two.trail))
    # (and with both of them fallen before it)
    two, logs, _, _ = world(600, lambda t: (0.0, 0.0, 0.0), ticks=lambda t: 1000 + t % 300, own=lambda t, at: None if 200 <= t < 300 else (0.0, 1.0, 0.0))
    text = "\n".join(logs)
    assert (two.falls, two.puts) == (1, 0) and "the second player has a unit, the level begun or set back, 1.0 from the first" in text and "after it had none" not in text, logs
    # without a unit for the first player it stands, and places that cannot be read are no places
    two, _, _, stick = world(200, lambda t: None)
    assert stick == (0.0, 0.0) and two.own == (0.0, 0.0, 0.0)
    assert second.triple((0.0, float("nan"), 1.0)) is None and second.triple(None) is None
    drive = load_drive()
    assert all(w in drive.WATCHES for w in second.READS)
    # the driver lets it come close but where the first one searches, and there too in the volumes that wait for both
    assert set(g for g in drive.FOR_BOTH if g < 1000) - {23} <= set(drive.GOALS)
    d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=shared"]))
    asked = []
    d.memory, d.play, d.moving = lambda address, size: None, lambda *more: None, lambda *more: None
    d.other = argparse.Namespace(look=lambda *more, **how: asked.append(how["close"]), words=lambda: "")
    for n, (goal, search, room) in enumerate(((13, None, -1000), (13, {"goal": 13}, -1000), (26, {"goal": 26}, -1000), (22, None, -1000), (13, None, 3115), (13, None, 3000))):
        d.s.update(lvl=1.0, play=1.0, goal=drive.GOALS.index(goal), passed=[], search=search, needs_room=room)     # (the menus are forgotten at a level's start)
        d.sample(100.0 + n, 3000 + 30 * n, {drive.VOLUMES: drive.VOLUMES3, drive.PLACE: struct.pack("<3f", 60.5, -9.2, 7.0), drive.SCENE: 0,
                                           drive.FACING: struct.pack("<3f", 1.0, 0.0, 0.0), drive.GAME_STATE: drive.CAMPAIGN_STATE})
    assert asked == [True, False, True, True, False, True], asked


@check
def second_player_rides_and_waits_with_the_first():
    """The second player on a made-up floor takes a seat beside the first one, whichever side of the vehicle has it, gives a vehicle
    without one up, gets out when it is left behind in it, and goes right into a volume that waits for both; the first one stands
    there until it is in, and in its vehicle until it sits."""
    import second
    drive = load_drive()

    def ride(door, at=(-5.0, 1.0, 0.0), leaves=None, steps=3000, seats=None, view=0.0):
        """The vehicle 2.0 round stands at (3, 0), its front along x; its seat is offered within 40 degrees of the side door, to one that
        looks so far beside its middle."""
        sent, logs, stick, face, sits, held, turning = [], [], (0.0, 0.0), 90.0, None, None, 0.0
        two = second.Second(sent.append, logs.append)
        car = {"handle": 0x50007, "seat": 0, "place": (3.0, 0.0, 0.0), "forward": (1.0, 0.0, 0.0), "seats": seats}
        for t in range(0, steps, 4):
            here = at if sits is None else (0.1, 0.4, 0.2)
            reads = {second.INDEX: 5, second.PLACE: struct.pack("<3f", *here), second.FACING: struct.pack("<3f", math.cos(math.radians(face)), math.sin(math.radians(face)), 0.0),
                     second.RIDE: 0xffffffff if sits is None else car["handle"], second.SEAT: 0xffff if sits is None else sits, second.RIDE_PLACE: struct.pack("<3f", *car["place"])}
            way, looks = math.degrees(math.atan2(at[1], at[0] - 3.0)), (math.degrees(math.atan2(-at[1], 3.0 - at[0])) - face + 180.0) % 360.0 - 180.0
            offered = sits is None and door is not None and abs((way - door + 180.0) % 360.0 - 180.0) < 40.0 and abs(looks - view) < 25.0 and math.dist(at[:2], (3.0, 0.0)) < 1.5
            reads[second.OFFER] = 1 << 16 | 5 if offered else 0
            del sent[:]
            off = leaves is not None and t >= leaves
            two.look(t / 30.0, t, reads, car["place"] if not off else (9.0, 0.0, 0.0), car=None if off else car, turn=lambda side, up: ("+0 pad 2 stick right %.3f 0" % side, 4))
            for l in [l for lines in sent for l in lines]:
                w = l.split()
                assert w[1:3] == ["pad", "2"], l
                if w[3:5] == ["stick", "left"]:
                    stick = float(w[5]), float(w[6])
                elif w[3:5] == ["stick", "right"] and w[0] == "+0":
                    face += float(w[5])
                elif w[3:5] == ["press", "x-button"]:
                    if sits is not None:
                        sits, at = None, (3.0, 1.6, 0.0)
                        continue
                    assert offered, (t, "pressed for nothing")
                    sits = 1
            if sits is None:
                f = math.cos(math.radians(face)), math.sin(math.radians(face))
                to = (at[0] + 0.26 * (f[1] * stick[0] + f[0] * stick[1]), at[1] + 0.26 * (-f[0] * stick[0] + f[1] * stick[1]), 0.0)
                free = lambda q: math.dist(q[:2], (3.0, 0.0)) >= 1.0
                at = next((q for q in (to, (to[0], at[1], 0.0), (at[0], to[1], 0.0)) if free(q)), at)
        return two, logs, sits, at
    for door in (90, -90, 180, 0):
        two, logs, sits, _ = ride(door)
        assert sits == 1 and two.sits[:2] == (0x50007, 1) and any("sits in seat 1 of the first one's vehicle" in l for l in logs), (door, logs)
        assert not two.comes(0x50007, (3.0, 0.0, 0.0)) and "in seat 1 at" in two.words()
    for view in (50.0, -50.0):          # (the seat's marker lies beside the middle)
        two, logs, sits, _ = ride(-90, view=view)
        assert sits == 1, (view, logs)
    two, logs, sits, _ = ride(90, seats=1)          # (one with one seat is not gone to at all)
    assert sits is None and two.refused == [0x50007] and [l for l in logs if "one seat" in l] and not [l for l in logs if "goes to" in l], logs
    two, logs, sits, _ = ride(None)
    assert sits is None and two.refused == [0x50007] and not two.comes(0x50007, (3.0, 0.0, 0.0)) and sum("no seat" in l for l in logs) == 1, logs
    two, logs, sits, at = ride(90, leaves=2000)
    assert sits is None and any("is out of its seat" in l for l in logs) and math.dist(at, (9.0, 0.0, 0.0)) < second.NEAR + 0.5, (logs, at)
    # a vehicle's seats: those to board it from and those that no player may take are not a comrade's (flags as three of the game's have them)
    d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None)
    for flags, seats in (((0x48014, 0x1070, 0x800, 0x800), 2), ((0x8801c, 0x10270, 0x10270, 0x800), 1), ((0x8014, 0x801), 1)):
        d.memory = lambda at, size: b"".join(struct.pack("<I", f) + bytes(drive.SEAT_SIZE - 4) for f in flags) if (at, size) == (0x9000, drive.SEAT_SIZE * len(flags)) else None
        assert d.seats_for_players({drive.RIDE_ROOM[1]: len(flags), drive.RIDE_ROOM[2]: 0x9000}) == seats, flags
    assert d.seats_for_players({}) is None
    # a volume 1.0 long that the first one stands at the near end of: the second goes into it beside it, not up to its back
    two, stick, at = second.Second(lambda lines: sent.extend(lines), lambda text: None), (0.0, 0.0), (0.0, 0.0, 0.0)
    b = (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (4.9, -2.0, -1.0), (1.0, 4.0, 3.0)
    for t in range(0, 900, 4):
        sent = []
        two.look(t / 30.0, t, {second.INDEX: 5, second.PLACE: struct.pack("<3f", *at), second.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)}, (5.0, 0.0, 0.0), into=b)
        for l in sent:
            stick = (float(l.split()[5]), float(l.split()[6])) if "stick left" in l else stick
        to = at[0] + 0.26 * stick[1], at[1] - 0.26 * stick[0], 0.0
        at = next((q for q in (to, (to[0], at[1], 0.0), (at[0], to[1], 0.0)) if math.dist(q, (5.0, 0.0, 0.0)) >= 0.6), at)
    assert drive.inside(at, b), at
    # the first one in it: it stands until the second has been in for some ticks, once; or for so long at the most, and not alone
    n = 6000 + 27
    reads = dict((drive.box_spec(27, f), struct.pack("<3f", *v)) for f, v in zip(drive.BOX_FIELDS, ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (4.9, -2.0, -1.0), (1.0, 4.0, 3.0))))
    assert n in drive.FOR_BOTH and drive.box(reads, 27) is not None
    for comes, most in ((300, 300 + drive.BOTH_FOR + 8), (10 ** 6, drive.BOTH_MOST + 8)):
        logs = []
        d = drive.Driver(lambda lines: 1, lambda: "", logs.append, opts=drive.parse_opts(["menus=shared"]))
        d.s["later"], two = 112, d.beside_me()
        assert not d.both(1.0, 1000, reads, (0.0, 0.0, 0.0))
        t = 0
        while t < 4000:
            two.own = (0.0, 0.0, 0.0) if t < comes else (5.2, 1.0, 0.0)
            if not d.both(t / 30.0, 1000 + t, reads, (5.0, 0.0, 0.0)):
                break
            assert d.s["both_now"] is not None
            t += 4
        assert most - 16 <= t <= most and not d.both(200.0, 9000, reads, (5.0, 0.0, 0.0)) and d.s["both_now"] is None, (t, logs)
    d.o["menus"] = "new:easy"
    d.s.pop("both_seen")
    assert not d.both(1.0, 1000, reads, (5.0, 0.0, 0.0)), "one player waits for nobody"


@check
def driver_passes_the_film():
    """A film in front of the screens: no menu press is made while it plays, a button of the driver's own ends it only where
    the game takes one, and the screen under it counts as up from its end. Past the menus (the film at the campaign's
    end) nothing is pressed."""
    drive = load_drive()
    state, flags, movie = drive.FILM_READS
    assert set(drive.FILM_READS) <= set(drive.WATCHES)
    for begun, over, bits, handle, wanted in ((0, 1, 0x1c6, 0x5000, None), (1, 1, 0x1c6, 0, None), (1, 1, 0x1c6, 0x5000, "may end"),
                                              (1, 0, 0x3c6, 0x5000, "goes on"), (1, 1, 0x3c6, 0x5000, "may end"),
                                              (1, 0, 0xe, 0x5000, "may end"), (1, 1, 0x40c, 0x5000, "goes on")):
        got = drive.read_film({state: begun | over << 24, flags: bits, movie: handle})
        assert got == wanted, (begun, over, bits, handle, got)
    assert drive.read_film({}) is None and drive.read_film({state: 0x01000001, flags: 2, movie: None}) is None

    def play(bits, read_at, length, menus="new", done=False):
        """A film from the start on, its map read at second read_at; the title under it. What was sent, and when."""
        sent, logs = [], []
        d = drive.Driver(lambda lines: sent.append((now[0], [l for l in lines if l.startswith("+")])), lambda: "", logs.append,
                         opts=drive.parse_opts(["menus=" + menus] if menus else []))
        d.memory = lambda address, size: None
        if done:
            d.s["menus_done"] = True
        now, ends = [0.0], [length]
        while now[0] < ends[0] + 10.0:
            now[0] += 0.25
            reads = {drive.GAME_STATE: drive.MENU_STATE, drive.MENU_READS[8]: 0x9, drive.MENU_READS[9]: 0}
            if now[0] < ends[0]:
                reads.update({state: 1 | (now[0] >= read_at) << 24, flags: bits, movie: 0x5000})
            n = len(sent)
            d.sample(now[0], 300 + int(30 * now[0]), reads)
            if len(sent) > n and sent[-1][1] == ["+0 tap x-button"] and now[0] >= read_at and bits & 2:
                ends[0] = min(ends[0], now[0] + 0.5)
        return [(t, l) for t, ls in sent for l in ls], ends[0], logs
    X, START = "+0 tap x-button", "+0 tap start-button"
    sent, end, logs = play(0x3c6, 5.0, 18.6)
    assert [l for _, l in sent] == [X, START] and 5.0 <= sent[0][0] < 5.5 and end < 6.0, (sent, end)
    assert end + drive.MENU_SHOWN <= sent[1][0] < end + drive.MENU_SHOWN + 1.0, (sent, end)
    assert any("no button ends it" in l for l in logs) and any("a button may end it" in l for l in logs) and \
        any("the film is over after" in l for l in logs), logs
    # one that takes no button, or whose map is never read before its end, plays out; the title's start comes after it
    for bits, read_at in ((0x3c6, 99.0), (0x40c, 0.0)):
        sent, end, _ = play(bits, read_at, 18.6)
        assert [l for _, l in sent] == [START] and sent[0][0] >= 18.6 + drive.MENU_SHOWN, sent
    # the next tap waits until the game has read the last one
    for made, taps in ((0, 1), (99, 5)):
        d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=new"]))
        d.made_line = made
        for k in range(20):
            d.pass_film(0.5 * k, {state: 1 | 1 << 24, flags: 2, movie: 0x5000})
        assert d.s["film"]["presses"] == taps, (made, d.s["film"])
    # and nothing is pressed once the menus are behind, or without the menus by their screens
    assert play(0xe, 0.0, 6.0, done=True)[0] == [] and play(0xe, 0.0, 6.0, menus="")[0] == []


@check
def driver_dry_run_and_beside():
    out = os.path.join(scratch(), "drive-dry")
    code, text = capture(["--script", "tutorial", "--name", "drv", "--seconds", "90", "--out", out, "--drive",
                          "--drive-opt", "hold13_max=4000", "--dry-run"])
    assert code == 0
    words = line(text, "command: ").split()
    assert os.path.samefile(words[1], os.path.join(ROOT, "port", "link.py"))
    beside = words[words.index("--sample-module") + 1:]
    assert os.path.samefile(beside[0], run.DRIVE) and words.count("--sample-module") == 1
    followed = beside[beside.index("--script") + 1]
    assert followed == os.path.join(out, "drv", "followed.txt")
    assert words[words.index("--pad-script") + 1] == followed, "the runtime must follow the run's copy"
    assert beside[beside.index("--opt") + 1] == "hold13_max=4000"
    assert beside[beside.index("--log") + 1] == os.path.join(out, "drv", "drive.log")
    assert beside[beside.index("--held") + 1] == os.path.join(out, "drv", "held.txt")
    assert words[words.index("--sample") + 1] == str(run.DRIVE_SAMPLE) == "0.12"
    assert words.count("--watch") == len(load_drive().WATCHES)
    assert "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1" in line(text, "run environment: ")
    settings = json.loads(line(text, "settings: "))
    assert settings["drive"] == {"opts": ["hold13_max=4000", "menus=new"], "held": settings["drive"]["held"], "replaced": 22}
    assert settings["drive"]["held"] > 100
    assert not os.path.exists(followed), "a dry run writes no file"
    for bad in (["--drive"], ["--script", "campaign", "--drive-opt", "cell=2"],
                ["--script", "tutorial", "--drive", "--drive-opt", "nothing=1"],
                ["--script", "tutorial", "--drive", "--link-arg=--sample-module=x.py"]):
        try:
            run.main(["--name", "drv", "--out", out, "--dry-run"] + bad)
            raise AssertionError("taken: %s" % bad)
        except SystemExit:
            pass
    for text_ in (run.HAND_OVER + "\n+1t stick left 0 0\n", run.GIVEN_BACK + "\n" + run.HAND_OVER + "\n",
                  run.HAND_OVER + "\n" + run.HAND_OVER + "\n" + run.GIVEN_BACK + "\n"):
        try:
            run.drive_cut(text_)
            raise AssertionError("a broken hand-over was taken")
        except ValueError:
            pass
    assert run.drive_cut("1 press a-button\n") == ("1 press a-button\n", [], 0)
    # the driver beside a run, called as link.py's --sample-module calls it: its words, the script's lines made
    # by the runtime's own lines, a driver loaded again when its file changes (what it knows kept), one that
    # does not load or fails kept out of the run's way
    drive = load_drive()
    assert drive.split_words(["--script", "S", "--log", "G", "--opt", "a=1", "--opt", "b=2"]) == {
        "--script": "S", "--log": "G", "--held": None, "--opt": ["a=1", "b=2"]}
    for bad in (["--script", "S"], ["--script", "S", "--log"], ["--script", "S", "--log", "G", "--watch", "x"]):
        try:
            drive.split_words(bad)
            raise AssertionError("taken: %s" % bad)
        except ValueError:
            pass
    work = os.path.join(scratch(), "beside")
    os.makedirs(work, exist_ok=True)
    mine = os.path.join(work, "drive.py")
    shutil.copy(run.DRIVE, mine)
    names = dict((n, os.path.join(work, n)) for n in ("script", "log", "held"))
    with open(names["held"], "w") as f:
        f.write("+1t stick left 0 0\n")
    import importlib.util
    spec = importlib.util.spec_from_file_location("play_beside_test", mine)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)

    class View:
        words = ["--script", names["script"], "--log", names["log"], "--held", names["held"], "--opt", "cell=2"]
        errors, reads, scripts, seconds = [], {}, None, 1.0

    view = View()
    mod.begin(view)
    view.errors = ["port runtime: gamepad script: 8.00 s (line 3): start-button down", "another line"]
    view.reads, view.scripts = {mod.VOLUMES: 3}, (77, [])
    mod.sample(view)
    side = mod.BESIDE[0]
    assert side.made == 3 and side.driver.made_line == 3 and side.driver.o["cell"] == 2.0
    assert side.driver.held == ["+1t stick left 0 0"] and side.driver.s["prev_tick"] == 77, side.driver.s
    side.driver.s["kept"] = 5
    side.driver.beside_me().trail, side.driver.beside_me().falls = [(1.0, 2.0, 3.0)], 4
    first_driver = side.driver
    with open(mine, "a") as f:
        f.write("\nMARK = 1\n")
    os.utime(mine, (1, 1))
    view.errors, view.seconds = [], 2.0
    mod.sample(view)
    assert side.driver is not first_driver and side.driver.s["kept"] == 5 and side.made == 3
    two, was = side.driver.beside_me(), first_driver.beside_me()
    assert two is not was and (two.trail, two.falls) == ([(1.0, 2.0, 3.0)], 4) and two.log == side.driver.log != was.log, vars(two)
    # (with an older link.py, which has no view.watch, nothing is asked; with it the file loaded again adds its
    # watches once)
    assert side.wanted is None
    grown = []
    view.watch = lambda *specs: grown.append(specs) or [specs[0]]
    mod.sample(view)
    assert grown == []
    os.utime(mine, (3, 3))
    mod.sample(view)
    mod.sample(view)
    assert len(grown) == 1 and grown[0] == tuple(mod.WATCHES), len(grown)
    with open(mine, "a") as f:
        f.write("this does not load\n")
    os.utime(mine, (2, 2))
    second_driver = side.driver
    mod.sample(view)
    assert side.driver is second_driver
    side.driver.sample = None
    for k in range(7):
        mod.sample(view)
    mod.end(view)
    with open(names["log"]) as f:
        logged = f.read()
    assert "drive.py loaded\n" in logged and "drive.py loaded again\n" in logged and "did not load" in logged
    assert logged.count("the driver failed at") == 5 and side.failures == 7, logged[-2000:]
    assert "the run's watches are now this file's %d; not to be read: 1\n" % len(mod.WATCHES) in logged, logged
    # --difficulty: taps of the direction pad before the difficulty screen's press, normal none
    kept = open(os.path.join(HERE, "scripts", "campaign.txt"), encoding="ascii").read()
    for goal, diff in enumerate(run.DIFFICULTIES):
        for opens in range(4):          # (a script that waits moves the focus itself, wherever the screen opens)
            got = run.with_difficulty(kept, diff, opens)
            own = [l.split()[:3] for l in got.split("\n") if run.DIFFICULTY_LINE in l.partition("#")[2]]
            assert own == [["screen:0xc", "focus", str(goal + 1)], ["screen:0xc:%d" % (goal + 1), "tap", "a-button"]], own
            assert (got == kept) == (diff == "normal") and got.count("\n") == kept.count("\n"), diff
    for name in ("campaign-timed", "campaign-slow", "tutorial"):
        with open(os.path.join(HERE, "scripts", name + ".txt")) as f:
            kept = f.read()
        assert run.with_difficulty(kept, "normal") == kept
        press = [l for l in kept.split("\n") if run.DIFFICULTY_LINE in l.partition("#")[2]][0]
        at = float(press.split()[0])
        for diff, way, n in (("easy", "dpad-up", 1), ("heroic", "dpad-down", 1), ("legendary", "dpad-down", 2)):
            got = run.with_difficulty(kept, diff).split("\n")
            i = got.index(press)
            assert len(got) == len(kept.split("\n")) + n
            for k in range(n):
                w = got[i - n + k].split()
                assert float(w[0]) == at - run.DIFFICULTY_LEAD + k and w[1:3] == ["tap", way], got[i - n + k]
        #  the screen opens on the difficulty chosen last: the taps go from there to the one asked for
        for opens in range(4):
            for goal, diff in enumerate(run.DIFFICULTIES):
                got = run.with_difficulty(kept, diff, opens).split("\n")
                taps = got[got.index(press) - abs(goal - opens):got.index(press)]
                at_entry = opens + sum({"dpad-up": -1, "dpad-down": 1}[w.split()[2]] for w in taps)
                assert at_entry == goal and len(got) == len(kept.split("\n")) + len(taps), (opens, diff, taps)
    # where a kept cache's next run finds the screen: the preferences' difficulty, normal with none
    folder = os.path.join(out, "cache", "remembers")
    os.makedirs(os.path.join(folder, "z"))

    def opens_on(**given):
        a = dict(out=out, cache="remembers", saves_from=None, forget_preferences=False, freeze_preferences=False)
        a.update(given)
        return run.remembered_difficulty(argparse.Namespace(**a))

    def prefs(where, value, size=run.PREFERENCES_SIZE):
        data = bytearray(size)
        struct.pack_into("<i", data, run.PREFERENCES_DIFFICULTY, value)
        with open(os.path.join(folder, *where), "wb") as f:
            f.write(data)
    assert opens_on() == 1 and opens_on(cache=None) == 1
    for value, want in ((0, 0), (1, 1), (2, 2), (3, 3), (9, 3), (-4, 0)):
        prefs(("z", "Preferences.dat"), value)
        assert opens_on() == want
    prefs(("z", "Preferences.dat"), 3)
    assert opens_on(forget_preferences=True) == 1 and opens_on(saves_from="kept") == 1
    assert opens_on(freeze_preferences=True) == 3 and opens_on(saves_from="kept", freeze_preferences=True) == 3
    prefs(("preferences.kept",), 2)
    assert opens_on() == 3 and opens_on(freeze_preferences=True) == 2
    code, text = capture(["--script", "tutorial", "--name", "dif4", "--seconds", "90", "--out", out, "--cache",
                          "remembers", "--difficulty", "easy", "--dry-run"])
    assert code == 0 and json.loads(line(text, "settings: "))["difficulty_opens"] == 3
    prefs(("z", "Preferences.dat"), 3, run.PREFERENCES_SIZE - 8)
    assert opens_on() == 1, "a file the game would not take"
    # what the play was: the driver's last reading before a level's play, not the menus' (normal)
    log = os.path.join(out, "difficulty.log")
    for lines, want in (([], None), (["0.2 s tick 0: the game's difficulty reads 1 (0 easy, ...)"], None),
                        (["0.2 s tick 0: the game's difficulty reads 1 (0 easy, ...)",
                          "189.0 s tick 4: the game's difficulty reads 3 (0 easy, ...)",
                          "669.1 s: the play begins (tick 1, was 7064)",
                          "700.0 s tick 9: the game's difficulty reads 1 (0 easy, ...)"], 3)):
        with open(log, "w") as f:
            f.write("".join("drive: %s\n" % l for l in lines))
        assert run.played_difficulty(log) == want, (lines, want)
    given = dict(json.loads(line(text, "settings: ")), drive={"opts": []})
    text = run.report_text(given, {"difficulty_played": 3, "driver": []}, [])
    assert "NOT the one asked for (easy)" in text and "opens on legendary" in text, text
    assert "NOT the one" not in run.report_text(given, {"difficulty_played": 0, "driver": []}, [])
    for bad in (("1 press a-button 8  # the title\n", "easy"), ("180 press a-button  # choose difficulty\n", "hard")):
        try:
            run.with_difficulty(*bad)
            raise AssertionError("taken: %r" % (bad,))
        except ValueError:
            pass
    code, text = capture(["--script", "campaign", "--name", "dif", "--seconds", "90", "--out", out,
                          "--difficulty", "legendary", "--dry-run"])
    assert code == 0 and json.loads(line(text, "settings: "))["difficulty"] == "legendary"
    words = line(text, "command: ").split()
    assert words[words.index("--pad-script") + 1] == os.path.join(out, "dif", "script.txt")
    assert not os.path.exists(os.path.join(out, "dif", "script.txt")), "a dry run writes no file"
    code, text = capture(["--script", "tutorial", "--name", "dif2", "--seconds", "90", "--out", out, "--drive",
                          "--difficulty", "easy", "--dry-run"])
    assert code == 0 and json.loads(line(text, "settings: "))["difficulty"] == "easy"
    try:
        run.main(["--name", "dif3", "--out", out, "--dry-run", "--difficulty", "easy"])
        raise AssertionError("--difficulty taken with no script")
    except SystemExit:
        pass
    # the report's lines from the driver's log
    logp = os.path.join(scratch(), "drive.log")
    with open(logp, "w") as f:
        f.write("drive: 1.0 s tick 3 volumes 7 pos - goal -\ndrive: 9.0 s t20: goal 27 done (inside 120 ticks)\n")
    assert run.driver_lines(logp) == ["9.0 s t20: goal 27 done (inside 120 ticks)"]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="only the checks whose name has this")
    args = ap.parse_args()
    test_settings.own(os.path.join(ROOT, "build", "play", "test-root"))
    passed = failed = skipped = 0
    try:
        for fn in CHECKS:
            if args.k not in fn.__name__:
                continue
            try:
                fn()
                print("pass  %s" % fn.__name__)
                passed += 1
            except Skip as e:
                print("skip  %s: %s" % (fn.__name__, e))
                skipped += 1
            except Exception as e:  # report every check, then fail
                print("FAIL  %s: %s: %s" % (fn.__name__, type(e).__name__, e))
                failed += 1
    finally:
        if _SCRATCH:
            shutil.rmtree(_SCRATCH[0], ignore_errors=True)
    print("port/play test: %d passed, %d failed, %d skipped" % (passed, failed, skipped))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
