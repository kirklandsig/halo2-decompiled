"""The gamepad scripts of port/menus/scripts: their settings line, their steps, and the rules a script keeps."""
import glob
import os
import re
import shlex

from runner import SCRIPTS
from runner.gamepads import DPAD
from runner.screen_names import NUMBER_RE
from saves import HARMS

# the options that a script's '# menus:' line may give, and how many values each takes
SCRIPT_OPTIONS = {"--seconds": 1, "--tag": 1, "--env": 1, "--link-arg": 1, "--graphics": 1,
                  "--port-opt": 1, "--every": 1, "--online-loopback": 1, "--cache": 1,
                  "--game-start": 0, "--preferences": 1, "--ends": 1, "--saves": 1, "--saves-new": 1,
                  "--saves-harm": 1, "--saves-given": 1, "--campaign": 0}
DEFAULTS = {"seconds": 300.0, "tag": "menus", "every": 3.0}
# --ends: the screen a path ends on, which no later press names, or any. Every path comes back to the main menu but for
# those that say so. dashboard:REASON is a path that leaves the game for the console's dashboard: the port has none and
# ends there.
ENDS = 0x6
ENDS_DASHBOARD = "dashboard:"
# --game-start: the script starts a game from a lobby on purpose, so the guard ends the run only for a campaign screen,
# and the steps in the game count from its level's start ('level mark', then '+SECONDS'). --campaign beside it: it goes
# through the campaign's menus on purpose, and nothing ends its run.
GAME_START = "--game-start"
CAMPAIGN = "--campaign"
PREFERENCES = ("reset", "frozen", "kept")               # what a run does with a kept cache's preferences (README.md)
# a step's comment names the screen that should be on top when it comes, and can name the row that should have the focus
# and the rows of its list: [0x6 4/5] is row 4 of 5, with a '?' for a number that the script cannot know
NOTE_RE = re.compile(r"\[(?P<id>0x[0-9a-fA-F]+|\d+|any)(?: (?P<row>\d+|\?)/(?P<rows>\d+|\?))?\]")


def script_settings(path):
    """A script's own run settings: (dict of option -> list of values, problems). The line is '# menus: OPTION VALUE
    ...'."""
    found, problems = {}, []
    with open(path) as f:
        for number, raw in enumerate(f, 1):
            text = raw.strip()
            if not text.startswith("# menus:"):
                continue
            try:
                words = shlex.split(text[len("# menus:"):])
            except ValueError as e:
                problems.append((number, "the settings line does not read: %s" % e))
                continue
            i = 0
            while i < len(words):
                word = words[i]
                name, eq, value = word.partition("=")
                if name in SCRIPT_OPTIONS and SCRIPT_OPTIONS[name] == 0:
                    if eq:
                        problems.append((number, "%s takes no value" % name))
                    found.setdefault(name, []).append("")
                    i += 1
                    continue
                if name not in SCRIPT_OPTIONS:
                    problems.append((number, "a setting this runner does not pass on: %s" % name))
                    i += 1
                    if not eq and i < len(words) and not words[i].startswith("--"):
                        i += 1  # its value
                    continue
                if not eq:
                    if i + 1 >= len(words):
                        problems.append((number, "%s needs a value" % name))
                        break
                    value = words[i + 1]
                    i += 1
                found.setdefault(name, []).append(value)
                i += 1
    return found, problems


def expected_screen(note):
    """The screen id a step's comment names in brackets: a number, 'any', or None when the comment names none."""
    m = NOTE_RE.search(note or "")
    if not m:
        return None
    if m.group("id") == "any":
        return "any"
    return int(m.group("id"), 0)


def expected_row(note):
    """The [row, rows] a step's comment names after the screen id, each None for '?', or None when the comment names no
    row."""
    m = NOTE_RE.search(note or "")
    if not m or m.group("row") is None:
        return None
    return [None if m.group(g) == "?" else int(m.group(g)) for g in ("row", "rows")]


def read_steps(play, path):
    """A script's steps, each with its gamepad (1 to 4), and its problems, as port/play's reader (PLAY) gives them."""
    steps, problems = play.read_script(path)
    return [dict(s) for s in steps], list(problems)


LEVEL_LINE_RE = re.compile(r"^\s*(?P<time>level\d*|\+?[0-9.]+[rt]?)\s+(?:pad\s+\d+\s+)?(?P<action>\S+)")


def level_offsets(path):
    """A game-start script's steps in the game: {line: seconds after the level's start} for each step after a 'level
    mark' line whose time and the times of the lines between are '+SECONDS' (the in-game steps), and the line of that
    mark (None when there is none). A step on another clock after the mark ends the counting (its seconds are the
    run's)."""
    offsets, mark, total = {}, None, None
    with open(path) as f:
        for number, raw in enumerate(f, 1):
            text = raw.split("#", 1)[0].strip()
            if not text:
                continue
            m = LEVEL_LINE_RE.match(text)
            if not m:
                continue
            word = m.group("time")
            if word.startswith("level"):
                mark, total = number, 0.0
                continue
            if total is None:
                continue
            if word.startswith("+") and word[-1] not in "rt":
                total += float(word[1:])
                offsets[number] = total
            else:
                total = None
    return offsets, mark


def check_script(play, path):
    """Everything wrong with a script: the runtime's format (port/play's reader, and this runner's for taps), a first
    comment line, a comment with a screen id on every step, time order, and the settings line."""
    steps, problems = read_steps(play, path)
    problems = list(problems)
    with open(path) as f:
        first = f.readline()
    if not first.startswith("#"):
        problems.append((1, "the first line is not a comment saying what the script is for"))
    last = -1.0
    for s in steps:
        if not s["note"]:
            problems.append((s["line"], "a step with no comment naming its screen"))
        elif expected_screen(s["note"]) is None:
            problems.append((s["line"], "a step whose comment gives no screen id in brackets"))
        if s["time"] is None:
            continue  # a +TIME after a line on another clock: only the run knows it
        if s["time"] < last:
            problems.append((s["line"], "a step before the step above it"))
        last = s["time"]
    for s in steps:
        if s["action"] == "press" and s["words"][0] in DPAD:
            problems.append((s["line"], "a d-pad button held down: the focus moves again at each slow frame (tap it)"))
    presses = [s for s in steps if s["action"] == "press"]
    if not presses or presses[0]["words"][0] != "start-button" or presses[0].get("pad", 1) != 1:
        problems.append((0, "the first press is not start (port/play's presses to the main menu)"))
    own, sp = script_settings(path)
    problems += sp
    for value in own.get("--preferences", []):
        if value not in PREFERENCES:
            problems.append((0, "--preferences takes %s, not %s" % (", ".join(PREFERENCES), value)))
    if "--preferences" in own and "--cache" not in own:
        problems.append((0, "--preferences goes with --cache (a run without one has a fresh z:)"))
    if CAMPAIGN in own and GAME_START not in own:
        problems.append((0, "--campaign goes with --game-start (its steps in the level count from its start)"))
    for value in own.get("--saves-harm", []):
        if value not in HARMS or "--saves" not in own:
            problems.append((0, "--saves-harm takes %s beside --saves, not %s" % (", ".join(sorted(HARMS)), value)))
    for value in own.get("--ends", []):
        if value != "any" and not NUMBER_RE.match(value) and not re.match(ENDS_DASHBOARD + r"\d+$", value):
            problems.append((0, "--ends takes a screen id, any or %sREASON, not %s" % (ENDS_DASHBOARD, value)))
    return steps, problems


def script_paths(names):
    if not names:
        return sorted(glob.glob(os.path.join(SCRIPTS, "*.txt")))
    out = []
    for n in names:
        for cand in (n, os.path.join(SCRIPTS, n), os.path.join(SCRIPTS, n + ".txt")):
            if os.path.isfile(cand):
                out.append(os.path.abspath(cand))
                break
        else:
            raise SystemExit("menus/run.py: no script %r in port/menus/scripts" % n)
    return out
