"""Gamepad scripts, read the way the runtime reads them (port/runtime/gamepad_script.c)."""
import os
import re

from harness import PLAY

SCRIPTS = os.path.join(PLAY, "scripts")
# the game's button names, as its text parser has them (port/runtime/README.md, "A scripted gamepad")
BUTTONS = ["a-button", "b-button", "x-button", "y-button", "black-button", "white-button",
           "left-trigger", "right-trigger", "dpad-up", "dpad-down", "dpad-left", "dpad-right",
           "start-button", "back-button", "left-thumb", "right-thumb"]
ACTIONS = ("press", "down", "up", "tap", "stick", "focus", "release", "unplug", "plug", "mark", "drop")
PADS = 4                    # the gamepads a script may name (pad N before the action)
# a step that waits for a screen of the game's (screen:ID, screen:ID:ROW, the same with maybe), or
# for players in its session
WAIT_RE = re.compile(r"^(?:(?:screen|maybe):(?P<screen>0x[0-9a-fA-F]+|\d+)(?::(?P<row>[1-9]\d*))?|"
                     r"players:(?P<players>[1-9]\d*))$")
NO_TIME = ("the time is not a number (seconds, or reads or ticks with an r or a t; level, or levelN from 1; screen:ID "
           "or maybe:ID with or without :ROW, players:N): %s")


def read_amount(word):
    """A time or a hold as (value, clock): seconds, or the game's reads of the gamepad with an r after a whole number,
    or its ticks with a t. ValueError if it is none."""
    if len(word) >= 2 and word[-1] in "rt":
        if not word[:-1].isdigit():
            raise ValueError(word)
        return int(word[:-1]), "reads" if word[-1] == "r" else "ticks"
    return float(word), "seconds"


def read_when(word):
    """A step's time word as (value, clock, relative): something to wait for (clock "screens" or "players", relative
    "wait"); an amount or +amount; level, the next level after the line before, or levelN, the Nth since the script's
    start (clock "levels"); or now and now+amount, from the moment the runtime reads the line (relative "now").
    ValueError if it is none."""
    if ":" in word:
        m = WAIT_RE.match(word)
        if not m:
            raise ValueError(word)
        if m.group("players"):
            return int(m.group("players")), "players", "wait"
        return int(m.group("screen"), 16 if m.group("screen")[:2] == "0x" else 10), "screens", "wait"
    if word == "now" or word.startswith("now+"):
        return read_amount("0" if word == "now" else word[4:]) + ("now",)
    if word.startswith("level"):
        if word == "level":
            return 1, "levels", True
        if not word[5:].isdigit() or int(word[5:]) < 1:
            raise ValueError(word)
        return int(word[5:]), "levels", False
    relative = word.startswith("+")
    return read_amount(word[1:] if relative else word) + (relative,)


def wrong_words(action, words, clock, pad):
    """What is wrong with an action's words, or None."""
    if action in ("press", "down"):
        if not words or words[0] not in BUTTONS or len(words) > 2:
            return "a button the game does not name"
        if len(words) == 2:
            try:
                amount = read_amount(words[1])[0] if action == "press" else float(words[1])
            except ValueError:
                return "an amount that is not a number"
            if amount <= 0 if action == "press" else not 0 <= amount <= 1:
                return "a hold time or amount out of its range"
    elif action in ("up", "tap"):
        if len(words) != 1 or words[0] not in BUTTONS:
            return "a button the game does not name"
    elif action == "stick":
        if len(words) != 3 or words[0] not in ("left", "right"):
            return "a stick step needs left or right and two positions"
        try:
            if any(abs(float(v)) > 1 for v in words[1:]):
                return "a stick position outside -1 to 1"
        except ValueError:
            return "a stick position that is not a number"
    elif action == "focus":
        if len(words) != 1 or not re.match(r"^[1-9]\d*$", words[0]):
            return "focus takes the number of a row, from 1"
    elif words:
        return "words after an action that takes none"
    elif action == "plug" and clock == "reads" and pad == 1:
        return "plug takes a time in seconds (the game does not read an empty port)"
    return None


def read_script(path):
    """script_steps' answer for a file."""
    with open(path) as f:
        return script_steps(f)


def script_steps(lines):
    """A script's steps and its problems, one step a line, # begins a comment: ([{line, time, clock, pad, action, words,
    note, wait}], [(line, words)]). clock is "seconds", "reads", "ticks", "levels", "screens" or "players"; note is the
    line's comment; wait the word of a line that waits. The time is None where only the run knows it: for a line that
    waits, a now line, a +TIME on another clock than the line before, and each +TIME after one of these."""
    steps, problems = [], []
    previous, previous_clock = 0.0, "seconds"
    for number, raw in enumerate(lines, 1):
        text, _, note = raw.rstrip("\n").partition("#")
        words = text.split()
        if not words:
            continue
        try:
            value, clock, relative = read_when(words[0])
        except ValueError:
            problems.append((number, NO_TIME % words[0]))
            continue
        if relative in ("now", "wait"):
            at = None
        elif not relative or not steps:     # (the script's start is 0 on every clock)
            at = value
        else:
            at = previous + value if previous_clock == clock and previous is not None else None
        if at is not None and at < 0:
            problems.append((number, "a time before the script's start"))
            continue
        when, pad, rest = words[0], 1, words[1:]
        if rest[:1] == ["pad"]:
            if len(rest) < 2 or not rest[1].isdigit() or not 1 <= int(rest[1]) <= PADS:
                problems.append((number, "pad takes a number from 1 to 4"))
                continue
            pad, rest = int(rest[1]), rest[2:]
        if not rest or rest[0] not in ACTIONS:
            problems.append((number, "no action this script knows"))
            continue
        wrong = wrong_words(rest[0], rest[1:], clock, pad)
        if wrong:
            problems.append((number, wrong))
            continue
        previous, previous_clock = at, clock
        steps.append({"line": number, "time": at, "clock": clock, "pad": pad, "action": rest[0], "words": rest[1:],
                      "note": note.strip(), "wait": when if relative == "wait" else None})
    return steps, problems


def find_script(name):
    """A script by its name in port/play/scripts, with or without .txt, or by its path."""
    if name is None:
        return None
    for path in (name, os.path.join(SCRIPTS, name), os.path.join(SCRIPTS, name + ".txt")):
        if os.path.isfile(path):
            return os.path.abspath(path)
    raise SystemExit("run.py: no gamepad script %r (port/play/scripts has: %s)" % (
        name, ", ".join(sorted(os.path.splitext(n)[0] for n in os.listdir(SCRIPTS)) if os.path.isdir(SCRIPTS)
                        else ["nothing"])))
