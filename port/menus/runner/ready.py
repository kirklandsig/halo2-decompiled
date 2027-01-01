"""--ready: a script's steps as the runner makes them itself, their times, and the clock the copies of one game
share."""
import os
import threading

from measures.probe import probe_name
from runner.groups import group_clocks
from runner.scripts import expected_row, expected_screen, level_offsets, read_steps

# With --ready the runner follows a shared clock and appends steps to a copy of the script. A press waits for
# its named screen and row or until its wait runs out. It goes as a tap, held until read once.
# The runner sends a level mark with the preceding step and handles {program stops} itself. On a busy machine
# a press by the clock alone could come before its screen.
READY_LEAST, READY_MOST = 5.0, 600.0        # how long a press may be told to wait for its screen, in seconds
# The run ends when this many steps other than level marks exhaust their waits.
READY_FAILS = 2
# After the group's last step, wait at least READY_END seconds for a normal finish.
# The expected final screen must stay on top for a while too, unless any screen is allowed (step_driver.py's
# READY_END_SCREEN).
# End the run after READY_END_MOST seconds even if the expected screen never appears.
READY_END, READY_END_MOST = 12.0, 60.0
READY_ROOM = 900.0                          # more seconds for the time limit, since the runner ends the run
MIN_REPORTED_WAIT_SECONDS = 0.05
# {program stops} in a step's comment: the program ends there, without a word
PROGRAM_STOPS = "program stops"
READY_COMMENT = "# made by port/menus/run.py when the game is ready for it: "


def ready_steps(play, path):
    """Return the steps for --ready in script order and a list of problems with their line numbers.
    Each step has its line number and the text the runner uses. The level and press flags identify level marks
    and button presses. The pad index starts at 0. A press has a button and may name a screen ID and a row
    in its comment. The row is [row, row count]. An unspecified screen or row is None.
    The probe field names a measurement or "program stops". The stops flag asks the runner to end the program.
    The runner knows seconds and the start of the level. Times in game reads or ticks are problems."""
    steps, _ = read_steps(play, path)
    offsets, mark = level_offsets(path)
    out, problems = [], []
    for s in steps:
        level = s["line"] == mark
        if not level and s["time"] is None and s["line"] not in offsets or s.get("clock") in ("reads", "ticks"):
            problems.append((s["line"], "--ready takes times in seconds and one level mark, not this one"))
            continue
        press = s["action"] in ("press", "tap")
        words = s["words"][:1] if press else s["words"]
        pad = s.get("pad", 1)
        screen = expected_screen(s["note"]) if press else None
        probe = probe_name(s["note"])
        out.append({"line": s["line"], "level": level, "press": press, "pad": pad - 1,
                    "button": words[0] if press else None, "screen": screen if isinstance(screen, int) else None,
                    "row": expected_row(s["note"]) if press else None, "probe": probe, "stops": probe == PROGRAM_STOPS,
                    "text": "level mark" if level else " ".join(
                        ["+0"] + (["pad %d" % pad] if pad != 1 else []) + ["tap" if press else s["action"]] + words)})
    return out, problems


def ready_times(play, group, pace=1.0):
    """Return one {line: second} mapping for each path in GROUP, in group order.
    Use the script's times before the level starts. The first timed step common to the script clock and the
    group clock tells us where the group's first level starts in script seconds. Add the offset from group_clocks
    for each copy's level so steps in different copies keep their order. If the clocks have no such step in
    common, use the previous step's time for the level mark.

    A step never comes before the previous step in its copy. Multiply all the resulting times by PACE."""
    scripts = []
    for path in group:
        offsets, mark = level_offsets(path)
        scripts.append({"steps": read_steps(play, path)[0], "offsets": offsets, "mark": mark})
    clocks = group_clocks(scripts)
    group_start_in_script_seconds = next((
        step["time"] - clock[step["line"]]
        for script, (_, clock) in zip(scripts, clocks) for step in script["steps"]
        if step["time"] is not None and step["line"] in clock and step["line"] not in script["offsets"]
    ), None)
    out = []
    for x, (level, _) in zip(scripts, clocks):
        times, last = {}, 0.0
        start = None
        for s in x["steps"]:
            n = s["line"]
            if n == x["mark"]:
                at = start = last if group_start_in_script_seconds is None else group_start_in_script_seconds + level
            elif n in x["offsets"]:
                at = (start if start is not None else last) + x["offsets"][n]
            else:
                at = s["time"] if s["time"] is not None else last
            last = max(last, at)
            times[n] = last * pace
        out.append(times)
    return out


def ready_copy(path, out_dir, write=True):
    """Write the copy of a script that the harness gets with --ready. Return (the copy's path, its count of lines).
    The copy goes to OUT_DIR and keeps the script line for line, with every step turned into a comment.
    With WRITE False, write nothing and return the same pair."""
    with open(path) as f:
        lines = f.read().splitlines()
    copy = os.path.abspath(os.path.join(out_dir, os.path.basename(path)))
    if write:
        os.makedirs(out_dir, exist_ok=True)
        with open(copy, "w") as f:
            f.write("".join("%s%s\n" % (READY_COMMENT if l.split("#", 1)[0].strip() else "", l) for l in lines))
    return copy, len(lines)


class ReadyClock:
    """The clock of the COPIES of one game. It uses the start time supplied by the last copy to check in
    and stands still during step waits and films. It also knows which copies have made their last step, how many
    steps other than level marks exhaust their waits, and why the whole group ends early (FAILED), if it does."""

    def __init__(self, copies):
        self.copies = copies
        self.lock = threading.Lock()
        self.begun, self.held, self.done = set(), set(), set()
        # when the clock started, since when it stands still, and when a copy last made its final step
        self.start = self.since = self.last = self.failed = None
        # the seconds it stood still in all, and the count of steps other than level marks that exhaust their waits
        self.lost, self.fails = 0.0, 0
        self.shared = {}        # (what the copies' measurements tell each other)

    def begin(self, who, now):
        with self.lock:
            self.begun.add(who)
            if len(self.begun) == self.copies and self.start is None:
                self.start = now

    def time(self, now):
        with self.lock:
            if self.start is None:
                return None
            return (self.since if self.held else now) - self.start - self.lost

    def hold(self, who, now):
        with self.lock:
            if not self.held:
                self.since = now
            self.held.add(who)

    def let_go(self, who, now):
        with self.lock:
            if who in self.held:
                self.held.discard(who)
                if not self.held:
                    self.lost += now - self.since

    def finish(self, who, now):
        with self.lock:
            self.done.add(who)
            self.last = now

    def gave_up(self):
        with self.lock:
            self.fails += 1
            if self.fails >= READY_FAILS and not self.failed:
                self.failed = "%d presses were made without the screen or row their steps name" % self.fails

    def fail(self, why):
        with self.lock:
            self.failed = self.failed or why

    def leave(self, who, now):
        """A copy whose run is over: the others do not wait for it."""
        self.let_go(who, now)
        if who not in self.done:
            self.fail("%s ended before its last step" % who)


def ready_words(ready):
    """Return the table's line on the steps that the runner made with --ready and on their waits.
    READY is the "ready" entry of Watch.readings. A row of its "made" is [script line, run second, seconds waited].
    A row of its "finds" is [run second, script line]."""
    made = ready["made"]
    late = [m for m in made if m[2] >= MIN_REPORTED_WAIT_SECONDS]
    text = "steps made by the runner, each once its screen and row were up (--ready): %d, of which %d waited, %.1f s " \
           "in all" % (len(made), len(late), sum(m[2] for m in late))
    if late:
        longest = max(late, key=lambda m: m[2])
        text += ", the longest %.1f s (line %d)" % (longest[2], longest[0])
    if ready["failed"]:
        text += "; made without them after %g s: line%s %s" % (
            ready["most"], "" if len(ready["failed"]) == 1 else "s", ", ".join(str(n) for n in ready["failed"]))
    moves = ready.get("moves")
    if moves:
        _, _, row, wanted, rows, line = moves[0]
        text += "; the main menu opened on row %d of %d, the choice made last in the kept preferences: %d move%s of " \
                "the runner's own brought the focus to row %d for line %d" % (
                    row, rows, len(moves), "" if len(moves) == 1 else "s", wanted, line)
    finds = ready.get("finds")
    if finds:
        text += ("; the games list lost its focus to its first entry: %d move%s of the runner's own brought it back "
                 "for line %s" % (len(finds), "" if len(finds) == 1 else "s",
                                  ", ".join(sorted(set(str(f[1]) for f in finds)))))
    if ready.get("films"):
        text += "; films in front of the screens, which no step's wait counts: %s" % ", ".join(
            "from %.1f s to %s" % (a, "the end" if b is None else "%.1f s" % b) for a, b in ready["films"])
    return text


def append_lines(script, lines):
    """Adds LINES to the end of the followed SCRIPT, which the runtime goes on reading.
    The runtime schedules its next check 50 ms after each check."""
    with open(script, "a") as f:
        f.write("".join(lines))
