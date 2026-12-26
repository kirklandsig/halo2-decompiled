"""Copies of the scripts for another machine: with longer waits around a game (--slack), or every wait shorter
(--pace)."""
import os
import re
import tempfile

from runner.scripts import GAME_START, expected_screen, level_offsets, read_steps, script_settings

# --slack: the finish countdown (7 game seconds) and the joining screen over a system link level's first frames come at
# the machine's own speed: 17 to 20 s and 2 to 3 s of the run's clock at 6 to 12 frames a second, up to 108 s and 65 s
# at 1 to 2 and less. A game-start script's first press in a game and its first on the post-game statistics are for
# the first, so a slow machine plays copies that wait longer before both (slack_copies). LEVEL_START_AFTER: a level
# begins about this long after the A on a lobby's start entry.
LEVEL_START_AFTER = 12.0


def slack_groups(paths, every=False):
    """The game-start scripts among PATHS (EVERY: all of them) that play
    together: scripts whose
    --online-loopback names the same bases, the n-th script of each base in
    one group (two pairs on one pair of tags run one after the other); a
    script with no base is a group of its own."""
    groups, order, seen = {}, [], {}
    for path in paths:
        own, _ = script_settings(path)
        if GAME_START not in own and not every:
            continue
        bases = own.get("--online-loopback", [""])[-1].split(",")
        if bases == [""]:
            key = (path,)
        else:
            nth = seen[bases[0]] = seen.get(bases[0], 0) + 1
            key = (nth,) + tuple(sorted(bases))
        if key not in groups:
            order.append(key)
        groups.setdefault(key, []).append(path)
    return [groups[key] for key in order]


def slack_moments(scripts):
    """Where a group waits for a game's start or end: SCRIPTS is a list of {"steps",
    "offsets"} (read_steps, level_offsets), one a copy. Each step's second is
    put on one clock, from the first game's level start: a step before a
    script's level mark has the run's second less that start, a step after it counts from
    that copy's own level, which is a later one when the copy joined after
    the group's first A on a start entry. Returns the moments (each game's
    start, a late copy's own level, and the first press on the post-game
    statistics of each game, any copy's) and, for each script, its level's
    second and {line: second}."""
    def is_start(s):
        return (s["action"] in ("press", "tap") and s["words"][0] == "a-button" and expected_screen(s["note"]) == 0xe
                and "on the start entry" in s["note"])

    before = [s["time"] for x in scripts for s in x["steps"]
              if is_start(s) and s["line"] not in x["offsets"] and s["time"] is not None]
    if not before:
        return [], [(0.0, {}) for _ in scripts]
    zero = min(before) + LEVEL_START_AFTER
    starts = sorted([0.0] + [x["offsets"][s["line"]] + LEVEL_START_AFTER for x in scripts for s in x["steps"]
                             if is_start(s) and s["line"] in x["offsets"]])
    clocks, ends = [], []
    for late in (False, True):              # the copies in from the first game on, then the later ones
        for i, x in enumerate(scripts):
            joins = [s["time"] - zero for s in x["steps"] if s["line"] not in x["offsets"] and s["time"] is not None
                     and s["action"] in ("press", "tap") and expected_screen(s["note"]) == 0xd and "joins" in s["note"]]
            joined = max(joins) if joins else None
            if (joined is not None and joined > -LEVEL_START_AFTER) != late:
                continue
            level = 0.0
            if late:
                over = [e for e in ends if e <= joined]
                later = [s for s in starts if s > joined]
                level = later[0] if over and later else joined + LEVEL_START_AFTER
            clock = dict((s["line"], level + x["offsets"][s["line"]] if s["line"] in x["offsets"]
                          else s["time"] - zero) for s in x["steps"]
                         if s["line"] in x["offsets"] or s["time"] is not None)
            clocks.append((i, level, clock))
            ends += [clock[s["line"]] for s in x["steps"] if s["line"] in clock
                     and s["action"] in ("press", "tap") and expected_screen(s["note"]) == 0x10]
    moments = starts + sorted(set(level for _, level, _ in clocks) - set(starts))
    for i, start in enumerate(starts):
        until = starts[i + 1] if i + 1 < len(starts) else float("inf")
        inside = [e for e in ends if start <= e < until]
        if inside:
            moments.append(min(inside))
    return sorted(moments), [(level, clock) for _, level, clock in sorted(clocks, key=lambda c: c[0])]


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


STEP_TIME_RE = re.compile(r"^(\s*)(\+?)([0-9.]+)(\s+)")


def slack_copies(play, paths, slack, out_dir):
    """Copies of the game-start scripts among PATHS in OUT_DIR, line for line, that wait SLACK seconds more after each
    game's start and for its end: in every script of a group each step at or after such a moment (slack_moments) comes
    SLACK later, so the copies keep their order, and the time limit grows by SLACK for each moment and once for a level
    that begins late. Returns {path: copy}."""
    os.makedirs(out_dir, exist_ok=True)
    made = {}
    for group in slack_groups(paths):
        scripts = [{"steps": read_steps(play, p)[0], "offsets": level_offsets(p)[0]} for p in group]
        moments, clocks = slack_moments(scripts)
        for path, x, (level, clock) in zip(group, scripts, clocks):
            more = {}
            for moment in moments:
                first = [n for n in sorted(x["offsets"]) if clock.get(n, -1.0) >= moment and level <= moment]
                if first:
                    more[first[0]] = more.get(first[0], 0.0) + slack
                for s in x["steps"]:        # the run's own seconds, before this copy's level
                    if s["line"] not in x["offsets"] and clock.get(s["line"], -1.0) >= moment:
                        more[s["line"]] = more.get(s["line"], 0.0) + slack
            copy = os.path.join(out_dir, os.path.basename(path))
            with open(path) as f:
                lines = f.readlines()
            for i, line in enumerate(lines):
                if line.startswith("# menus:"):
                    lines[i] = re.sub(r"(--seconds[ =])([0-9.]+)", lambda m: "%s%g" % (
                        m.group(1), float(m.group(2)) + slack * (len(moments) + 1)), line)
                elif i + 1 in more:
                    m = STEP_TIME_RE.match(line)
                    word = "%s%g" % (m.group(2), float(m.group(3)) + more[i + 1])
                    room = len(m.group(2) + m.group(3) + m.group(4))
                    lines[i] = m.group(1) + word.ljust(room - 1) + " " + line[m.end():]
            write_if_changed(copy, "".join(lines))
            made[path] = os.path.abspath(copy)
    return made


# --pace: the waits between the scripts' presses are for a machine that draws a menu frame in 0.3 to 7 s. With most
# frames undrawn (--draw-frames) the game keeps about 30 a second, and most of a path's time is those waits. A copy at
# pace FACTOR has every wait and hold of the script times FACTOR, the same in every script, so the copies of a group
# keep their order and the presses, screens and rows are the script's own. PACE_HOLD: no hold gets shorter than this
# many seconds. PACE_ROOM: what a path's time limit keeps whatever the pace, for the waits that are the game's own (a
# countdown, a level's load, the finish countdown).
PACE_LEAST, PACE_HOLD, PACE_ROOM = 0.05, 2.0, 45.0
PACE_STEP_RE = re.compile(r"^(?P<at>\s*\+?)(?P<time>[0-9.]+)(?P<gap>\s+)(?P<pad>pad\s+\d+\s+)?"
                          r"(?P<action>[a-z]+)(?P<words>[^#\n]*?)(?P<room>[ \t]*)(?P<note>#.*)?$")
GAME_READING_RE = re.compile(r"\s*\+?[0-9][^#]*#.*\{game ")


def pace_line(line, pace):
    """A script's line at PACE: its time times PACE, a press's hold shortened no further than PACE_HOLD.
    A comment, a level mark and a step timed in the game's reads or ticks stay."""
    m = PACE_STEP_RE.match(line.rstrip("\n"))
    if not m or line.lstrip().startswith("#"):
        return line
    words = m.group("words").split()
    if m.group("action") == "press" and words:
        hold = float(words[1]) if len(words) > 1 else 0.5
        words[1:] = ["%g" % round(min(hold, max(PACE_HOLD, hold * pace)), 2)]
    at = "%s%g" % (m.group("at"), round(float(m.group("time")) * pace, 2))
    text = "%s %s" % (at.ljust(5), " ".join(((m.group("pad") or "") + " ".join([m.group("action")] + words)).split()))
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
