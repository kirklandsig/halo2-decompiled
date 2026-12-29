"""port/winplay/pad_scripts.py: the gamepad's scripts, and the copy of one that a run reads.

Each action line gives a time, an action with its arguments and an optional comment after "#". A "+" time counts
from the previous action. On the first action of a new batch it counts from when the runtime reads the batch.
The runtime turns a press into two steps, button down and button up.
A run can delay the first script (--script-delay) and extend its presses
(--script-hold). The hold applies to lines with "press" immediately after the time. It leaves lines with an
explicit pad number and the second script's presses unchanged. The copy can also add difficulty taps and a
second script (--then). Each line of the first script keeps its number and comment so the report's notes still fit."""

import os
import re

from winplay.paths import SCRIPTS, refuse

PRESS_DEFAULT_HOLD = 0.5        # seconds of a press with no hold time of its own (port/runtime/gamepad_script_lines.h)
THEN_GAP = 10.0                 # seconds between the first script's last step and a second script's start
THEN_MIN_REPEAT_SECONDS = 1
THEN_ROUNDS = 2000              # the most rounds of a repeated second script
# The answers count their pushes in the game's reads of the gamepad, one a frame. While frames come faster than so many of the
# game's ticks each, a read is given as that many ticks: a button would come up too soon for the game to see it otherwise
STEP_READ_TICKS = 2
# The taps assume the campaign's difficulty screen opens on Normal, its second entry. The game uses the saved
# difficulty.
# The script's line that chooses there names the screen in its
# comment; the taps to another entry begin DIFFICULTY_LEAD seconds before that press, one a second
DIFFICULTIES = ("easy", "normal", "heroic", "legendary")
DIFFICULTY_LINE, DIFFICULTY_LEAD = "choose difficulty", 8.0


def find_then(name):
    """A second script by its name in port/winplay/scripts, or its path."""
    for path in (name, os.path.join(SCRIPTS, name), os.path.join(SCRIPTS, name + ".txt")):
        if os.path.isfile(path):
            return os.path.abspath(path)
    names = sorted(os.path.splitext(n)[0] for n in os.listdir(SCRIPTS)) if os.path.isdir(SCRIPTS) else ["nothing"]
    refuse("no second script %r (port/winplay/scripts has: %s)" % (name, ", ".join(names)))


def timed_script(play, script):
    """Return the selected path, steps and problems, using NAME-timed.txt for a script with waits.
    Refuse the run if that file is missing. The harness needs times in seconds to delay and
    extend presses and schedule later steps. delayed_script writes the changes."""
    if not script:
        return script, [], []
    steps, problems = play.read_script(script)
    if not any(s.get("wait") for s in steps):
        return script, steps, problems
    timed = re.sub(r"\.txt$", "", script) + "-timed.txt"
    if not os.path.isfile(timed):
        refuse("%s waits for the game's screens and has no seconds, which this harness goes by (and there is no %s)" % (
            os.path.basename(script), os.path.basename(timed)))
    return timed, *play.read_script(timed)


def step_in_ticks(step):
    """STEP (action, words[, time]) with each hold or time in reads of the gamepad ("3r") given in the game's ticks ("6t"):
    STEP_READ_TICKS ticks for each read."""
    def ticks(word):
        return re.sub(r"^(\+?)(\d+)r$", lambda m: "%s%dt" % (m.group(1), int(m.group(2)) * STEP_READ_TICKS), word)
    return (step[0], [ticks(w) for w in step[1]]) + tuple(ticks(w) for w in step[2:])


def press_duration(step):
    """Return the scripted hold in seconds, using the runtime default if omitted."""
    words = step["words"]
    return float(words[1]) if len(words) > 1 else PRESS_DEFAULT_HOLD


def script_end(steps, hold=0.0):
    """Return the last step's end time in seconds, or 0 for no steps.
    Supply known step times and press durations in seconds. Count each press through its release,
    allowing at least HOLD seconds for it."""
    def held(s):
        return max(press_duration(s), hold) if s["action"] == "press" else 0.0
    return max((s["time"] + held(s) for s in steps), default=0.0)


# ---- one line changed

def line_words(raw):
    """(a line's words, its comment with the mark)"""
    text, mark, note = raw.partition("#")
    return text.split(), mark + note


def joined(words, note):
    return " ".join(words) + (" " if note else "") + note


def moved(words, seconds, first=False):
    """Move a time in seconds. Only the first step of the opening script needs its + time delayed."""
    if not words:
        return words
    relative = words[0].startswith("+")
    if relative and not first:
        return words
    try:
        when = float(words[0]) + seconds
    except ValueError:
        return words
    return [("%+g" if relative else "%g") % when] + words[1:]


def held_longer(words, hold):
    """Extend a press to at least HOLD seconds when "press" follows the time directly.
    Leave other lines and hold times that cannot be read as numbers unchanged."""
    if len(words) == 3 and words[1] == "press":
        return words + ["%g" % max(hold, PRESS_DEFAULT_HOLD)]
    if len(words) > 3 and words[1] == "press":
        try:
            if float(words[3]) < hold:
                return words[:3] + ["%g" % hold] + words[4:]
        except ValueError:
            pass
    return words


# ---- the second script

def then_plan(args, script, steps, delay):
    """Plan the start, duration, rounds and first line of the second script (--then).
    A dry run uses the original line count. delayed_script sets the actual first line after difficulty taps.
    "at" is its start in script seconds before DELAY. For a followed script, "first_end" includes DELAY
    when the first script has steps. A script shorter than one second runs once. Longer scripts can
    repeat up to the time limit, with at most THEN_ROUNDS rounds."""
    length, end = script_end(args.then_steps), script_end(steps, args.script_hold)
    at = args.then_at if args.then_at is not None else end + THEN_GAP if steps else 0.0
    rounds, planned_line = 1, 1
    if args.then_repeat and length >= THEN_MIN_REPEAT_SECONDS:
        remaining = max(0.0, args.seconds - at - delay)
        rounds = min(THEN_ROUNDS, int(remaining // length) + 1)
    if script:
        with open(script) as f:
            planned_line = sum(1 for _ in f) + 1
    then = {"path": args.then, "at": at, "length": length, "rounds": rounds, "first_line": planned_line}
    if args.pad == "follow":            # (follow_pad.FollowPad adds it, a round at a time as the run goes)
        then.update({"delay": delay, "followed": True, "first_end": end + delay if steps else 0.0})
    return then


def round_lines(raws, shift, number, rounds):
    """The lines that round NUMBER of a second script adds, from second SHIFT on: a heading, by which watched.then_steps()
    counts its steps, and the script's own lines RAWS; those with no step only in the first round."""
    lines = ["# the second script%s, from script second %g" % (", round %d" % number if rounds > 1 else "", shift)]
    for raw in raws:
        words, note = line_words(raw)
        if words:
            lines.append(joined(moved(words, shift), note))
        elif number == 1:
            lines.append(raw)
    return lines


def then_lines(then, delay):
    """Return the lines of every round of the second script.
    Set then["later_line"] to the line in the copy where the second round begins, or None for one round."""
    with open(then["path"]) as f:
        raws = [raw.rstrip("\n") for raw in f]
    lines, then["later_line"] = [], None
    for k in range(then["rounds"]):
        if k == 1:
            then["later_line"] = then.get("first_line", 1) + len(lines)
        lines += round_lines(raws, then["at"] + delay + k * then["length"], k + 1, then["rounds"])
    return lines


# ---- the copy

def difficulty_lines(lines, name):
    """The taps that choose the difficulty NAME from LINES. Choosing normal needs no taps or screen line.
    Other choices need a timed line naming the screen or raise ValueError."""
    if name not in DIFFICULTIES:
        raise ValueError("a difficulty is one of: %s" % ", ".join(DIFFICULTIES))
    moves = DIFFICULTIES.index(name) - 1
    if not moves:
        return []
    for words, note in map(line_words, lines):
        if DIFFICULTY_LINE in note and words and re.match(r"^\d+(\.\d+)?$", words[0]):
            at = float(words[0]) - DIFFICULTY_LEAD
            return ["%g tap %s  # --difficulty %s: the difficulty screen's entry %d of %d" % (
                at + k, "dpad-up" if moves < 0 else "dpad-down", name, DIFFICULTIES.index(name) + 1, len(DIFFICULTIES))
                for k in range(abs(moves))]
    raise ValueError("no line of the script names the difficulty screen (%r in its comment, a time in seconds)" %
                     DIFFICULTY_LINE)


def delayed_script(script, delay, out, hold=0.0, then=None, difficulty=None):
    """Write the copy of SCRIPT (None: an empty one) that a run reads to OUT, and return OUT.
    Move absolute times and a leading relative time by DELAY seconds. A press in the first script lasts at least HOLD
    seconds if it has no pad number and its hold is in seconds or omitted. The taps for DIFFICULTY and the rounds of the
    second script THEN go at the end. then["first_line"] is set to the second script's first line in the copy.
    Of a followed THEN only that line is set, and its rounds are added as the run goes.

    The delay and the hold have a reason. On a busy machine the game's first screens come later than a
    script expects, and a press before its screen is lost; and the menus draw a frame every few seconds only, so that a short
    press can fall between two reads of the gamepad."""
    with open(script or os.devnull) as f:
        lines = [raw.rstrip("\n") for raw in f]
    first = True
    for k, raw in enumerate(lines):
        words, note = line_words(raw)
        if not words:
            continue
        new = moved(words, delay, first=first) if delay else words
        first = False
        new = held_longer(new, hold) if hold else new
        if new != words:
            lines[k] = joined(new, note)
    if difficulty:
        lines += difficulty_lines(lines, difficulty)
    if then:
        if then.get("followed") and not lines:
            lines.append("")    # The copy always ends in a newline, even when empty.
        then["first_line"] = len(lines) + 1
        if not then.get("followed"):
            lines += then_lines(then, delay)
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n")
    return out


def pad_events(steps):
    """A script's steps in the order they are made: [(script second, order, line, action, words)], a press as a down and an
    up of its own. All times are taken as seconds, all pads as one."""
    got = []
    for s in steps:
        if s["action"] == "press":
            hold = press_duration(s)
            got.append((s["time"], len(got), s["line"], "down", s["words"][:1]))
            got.append((s["time"] + hold, len(got), s["line"], "up", s["words"][:1]))
        else:
            got.append((s["time"], len(got), s["line"], s["action"], list(s["words"])))
    return sorted(got, key=lambda e: e[:2])
