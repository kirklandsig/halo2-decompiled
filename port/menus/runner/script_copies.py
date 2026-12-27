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
# pace FACTOR has every wait and hold of the script times FACTOR, the same in every script, so the copies of a group
# keep their order and the presses, screens and rows are the script's own. A hold longer than PACE_HOLD can shrink
# to PACE_HOLD seconds. A shorter hold keeps its original duration. PACE_ROOM reserves time at every pace for the
# game's own waits (a countdown, a level's load, the finish countdown).
PACE_LEAST, PACE_HOLD, PACE_ROOM = 0.05, 2.0, 45.0
PACE_STEP_RE = re.compile(r"^(?P<at>\s*\+?)(?P<time>[0-9.]+)\s+(?P<pad>pad\s+\d+\s+)?"
                          r"(?P<action>[a-z]+)(?P<words>[^#\n]*?)[ \t]*(?P<note>#.*)?$")
GAME_READING_RE = re.compile(r"\s*\+?[0-9][^#]*#.*\{game ")


def pace_line(line, pace):
    """A script's line at PACE: its time times PACE, a press's hold shortened no further than PACE_HOLD.
    A comment, a level mark and a step timed in the game's reads or ticks stay."""
    m = PACE_STEP_RE.match(line.rstrip("\n"))
    if not m:
        return line
    words = m.group("words").split()
    if m.group("action") == "press" and words:
        hold = float(words[1]) if len(words) > 1 else 0.5
        words[1:] = ["%g" % round(min(hold, max(PACE_HOLD, hold * pace)), 2)]
    at = "%s%g" % (m.group("at"), round(float(m.group("time")) * pace, 2))
    pad = (m.group("pad") or "").split()
    text = "%s %s" % (at.ljust(5), " ".join(pad + [m.group("action")] + words))
    return (text.ljust(29) + " " + m.group("note") if m.group("note") else text) + "\n"


def pace_copy(path, pace, out_dir, reads=False):
    """A copy of the script in OUT_DIR, line for line, at PACE, its time limit at PACE too with PACE_ROOM more. With
    READS the runner makes the script's readings: one in a game ({game ...}) walks and fights as long as the game takes
    for it, whatever the pace, so such a path keeps its limit."""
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
