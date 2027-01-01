"""Reads and checks gamepad scripts for run.py and the tests.
Counts one step per action line even where the runtime makes two (port/runtime/gamepad_script_lines.h)."""
import os
import re

from harness import PLAY

SCRIPTS = os.path.join(PLAY, "scripts")
# the game's button names, as its text parser has them (port/runtime/docs/gamepad_script.md, "A scripted gamepad")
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
    """Parse a time or hold duration as (value, clock). A whole number followed by r counts reads of pad 1,
    and t counts game ticks. A bare number counts seconds. Raise ValueError on invalid input."""
    if len(word) >= 2 and word[-1] in "rt":
        if not word[:-1].isdigit():
            raise ValueError(word)
        return int(word[:-1]), "reads" if word[-1] == "r" else "ticks"
    return float(word), "seconds"


def read_when(word):
    """Parse a step's time as (value, clock, timing_mode). Raise ValueError on invalid input.
    "start" counts from the script's start (an absolute time or levelN).
    "previous" counts from the previous action or, for the first, the batch read (+amount or level).
    "now" counts from when the runtime reads the line. "wait" gives a screen ID or player count."""
    if ":" in word:
        m = WAIT_RE.match(word)
        if not m:
            raise ValueError(word)
        if m.group("players"):
            return int(m.group("players")), "players", "wait"
        return int(m.group("screen"), 16 if m.group("screen")[:2] == "0x" else 10), "screens", "wait"
    if word == "now":
        return 0.0, "seconds", "now"
    if word.startswith("level"):
        if word == "level":
            return 1, "levels", "previous"
        digits = word[len("level"):]
        level = int(digits) if digits.isdigit() else 0
        if level < 1:
            raise ValueError(word)
        return level, "levels", "start"
    if word.startswith("now+"):
        amount, mode = word[4:], "now"
    elif word.startswith("+"):
        amount, mode = word[1:], "previous"
    else:
        return read_amount(word) + ("start",)
    offset, clock = read_amount(amount)
    if offset >= 0:
        return offset, clock, mode
    raise ValueError(word)


def wrong_words(action, words, clock, pad):
    """Return the problem with an action's arguments or timing, or None if valid.
    Screen and player waits also count polls of pad 1. Plugging that pad back in needs another clock."""
    if action in ("press", "down"):
        if not words or words[0] not in BUTTONS or len(words) > 2:
            return "a button the game does not name"
        if len(words) == 2:
            try:
                if action == "press":
                    duration, _ = read_amount(words[1])
                    out_of_range = duration <= 0
                else:
                    pressure = float(words[1])
                    out_of_range = not 0 <= pressure <= 1
            except ValueError:
                return "an amount that is not a number"
            if out_of_range:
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
    elif action == "plug" and pad == 1 and clock in ("reads", "screens", "players"):
        return "pad 1 plug takes a time in seconds, ticks or levels (the game does not read an empty port)"
    return None


def read_script(path):
    """Read a script file and return its steps and its list of (line number, message) problems."""
    with open(path) as f:
        return script_steps(f)


def script_steps(lines):
    """Parses a gamepad script into steps and reports problems as (line, message) pairs.
    Each step keeps its line number, comment after # and any wait word. The time is None for waits and now,
    and for a relative time if the previous step has no known time or uses another clock."""
    steps, problems = [], []
    previous, previous_clock = 0.0, "seconds"
    for number, raw in enumerate(lines, 1):
        text, _, note = raw.rstrip("\n").partition("#")
        words = text.split()
        if not words:
            continue
        try:
            value, clock, timing_mode = read_when(words[0])
        except ValueError:
            problems.append((number, NO_TIME % words[0]))
            continue
        if timing_mode in ("now", "wait"):
            at = None
        elif timing_mode == "start" or not steps:     # (the script's start is 0 on every clock)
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
        action, *arguments = rest
        wrong = wrong_words(action, arguments, clock, pad)
        if wrong:
            problems.append((number, wrong))
            continue
        previous, previous_clock = at, clock
        steps.append({"line": number, "time": at, "clock": clock, "pad": pad, "action": action, "words": arguments,
                      "note": note.strip(), "wait": when if timing_mode == "wait" else None})
    return steps, problems


def find_script(name):
    """Return the absolute path of a script, given by its path or by its name in port/play/scripts, with or
    without .txt. Return None for no name. Raise SystemExit if there is no such script."""
    if name is None:
        return None
    for path in (name, os.path.join(SCRIPTS, name), os.path.join(SCRIPTS, name + ".txt")):
        if os.path.isfile(path):
            return os.path.abspath(path)
    raise SystemExit("run.py: no gamepad script %r (port/play/scripts has: %s)" % (
        name, ", ".join(sorted(os.path.splitext(n)[0] for n in os.listdir(SCRIPTS)) if os.path.isdir(SCRIPTS)
                        else ["nothing"])))
