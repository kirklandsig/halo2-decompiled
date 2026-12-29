"""Scale waits in seconds for --pace. Start with pace_copy for a script or pace_line for one step."""
import os
import re
import tempfile


def write_if_changed(path, text):
    """Write TEXT to PATH in one move, and not at all when it is there already: a run in progress may be reading the
    file of that name."""
    if os.path.exists(path):
        with open(path) as f:
            if f.read() == text:
                return
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path) or ".", prefix="menus-")
    with os.fdopen(fd, "w") as f:
        f.write(text)
    os.replace(tmp, path)


# --pace: the waits between the scripts' presses are for a machine that draws a menu frame in 0.3 to 7 s. With most
# frames undrawn (--draw-frames) the game keeps about 30 a second, and most of a path's time is those waits. A copy at
# pace FACTOR scales waits in seconds by the same factor in every script so the copies of a group keep their order.
# The presses, screens and rows are the script's own. Shorten holds no further than PACE_HOLD seconds and leave
# shorter holds at their original duration before rounding. Round times and holds to two decimal places.
# PACE_LEAST is the smallest FACTOR that --pace takes.
# PACE_ROOM reserves time at every pace for the game's own waits (a countdown, a level's load, the finish countdown).
PACE_LEAST, PACE_HOLD, PACE_ROOM = 0.05, 2.0, 45.0
DEFAULT_HOLD_SECONDS = 0.5  # PORT_SCRIPT_DEFAULT_HOLD in port/runtime/gamepad_script_lines.h
PACE_STEP_RE = re.compile(r"^(?P<at>\s*\+?)(?P<time>[0-9.]+)\s+(?P<pad>pad\s+\d+\s+)?"
                          r"(?P<action>[a-z]+)(?P<words>[^#\n]*?)[ \t]*(?P<note>#.*)?$")
GAME_READING_RE = re.compile(r"\s*\+?[0-9][^#]*#.*\{game ")


def pace_line(line, pace):
    """Return the script line with its SECONDS or +SECONDS time multiplied by PACE for plain decimal times.
    For a press timed in seconds, give the hold in seconds or omit it. Shorten a hold only down to PACE_HOLD.
    Leave comments, level marks and steps timed with now, now+SECONDS, game reads or ticks unchanged."""
    m = PACE_STEP_RE.match(line.rstrip("\n"))
    if not m:
        return line
    words = m.group("words").split()
    if m.group("action") == "press" and words:
        hold = float(words[1]) if len(words) > 1 else DEFAULT_HOLD_SECONDS
        words[1:] = ["%g" % round(min(hold, max(PACE_HOLD, hold * pace)), 2)]
    at = "%s%g" % (m.group("at"), round(float(m.group("time")) * pace, 2))
    pad = (m.group("pad") or "").split()
    text = "%s %s" % (at.ljust(5), " ".join(pad + [m.group("action")] + words))
    return (text.ljust(29) + " " + m.group("note") if m.group("note") else text) + "\n"


def pace_copy(path, pace, out_dir, reads=False):
    """Write a copy of the script to OUT_DIR, line for line, with its waits at PACE. Return the copy's path.
    The time limit is scaled by PACE too and gets PACE_ROOM seconds more.
    READS tells that the runner takes the measurements that the steps ask for. One in a game ({game ...}) walks and
    fights as long as the game takes for it, whatever the pace, so a script with such a step keeps its limit."""
    os.makedirs(out_dir, exist_ok=True)
    copy = os.path.join(out_dir, os.path.basename(path))
    with open(path) as f:
        lines = f.readlines()
    whole = reads and any(GAME_READING_RE.match(line) for line in lines)
    for i, line in enumerate(lines):
        if line.startswith("# menus:"):
            lines[i] = line if whole else re.sub(r"(--seconds[ =])([0-9.]+)", lambda m: "%s%d" % (
                m.group(1), round(float(m.group(2)) * pace + PACE_ROOM)), line)
        else:
            lines[i] = pace_line(line, pace)
    write_if_changed(copy, "".join(lines))
    return os.path.abspath(copy)
