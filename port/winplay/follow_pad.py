"""port/winplay/follow_pad.py: the gamepad played by port/runtime's own script reader, to whose script lines are added as the
run goes (--pad follow).

With FOLLOW_SETTING the reader reads its file again some times a second, from the end of its last whole line. Each line added
becomes a step, and a "+" time on it counts from the line before, or from the moment it was read. So nothing is written into
the run's process, and every step is made on the game's own gamepad path. The rounds of a second script (--then) are added
one at a time, each once the last step of the one before was made, and the answers' steps as they choose them."""

import os
import re
import time

from winplay.pad_notes import PAD_STEP_RE
from winplay.pad_scripts import round_lines
from winplay.paths import ROOT

FOLLOW_SETTING = "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW"
SCRIPT_SOURCE = os.path.join(ROOT, "port", "runtime", "gamepad_script.c")
PAD_HEAD_RE = re.compile(r"^port runtime: gamepad script: (.*): (\d+) lines?, (\d+) steps?; a gamepad in the "
                         r"first port(.*)$")
FOLLOWED_TEXT = "; the file is followed"


def follow_known(path=SCRIPT_SOURCE):
    """Whether port/runtime's script reader can follow its file: its source has the setting's name."""
    try:
        with open(path) as f:
            return FOLLOW_SETTING in f.read()
    except OSError:
        return False


class FollowPad:
    """The run's script copy at PATH. LINES: the run's lines as they come, with the runtime's notes of the steps it made;
    FIRST_EVENTS: the first script's steps; THEN: the second script's plan, THEN_RAWS: its lines; LIMIT: no round is added
    past this script second."""

    drops = True                    # the reader knows a "drop" line, which takes away the steps that still wait

    def __init__(self, path, lines, first_events, then=None, then_raws=(), limit=None):
        self.path, self.lines, self.then, self.then_raws, self.limit = path, lines, then, list(then_raws), limit
        with open(path) as f:
            self.count = sum(1 for _ in f)  # the copy's lines so far
        self.length = os.path.getsize(path)     # and its bytes, after the last write
        self.seen = 0               # the run's lines looked at
        self.began, self.found_at = None, None  # when the runtime said it reads the copy: time.time(), and a run second
        self.followed = None        # whether it said that it follows it
        self.added, self.steps_added, self.by_others = 0, 0, 0  # lines and steps added, and lines somebody else added
        self.rounds, self.later_line = 0, None  # the rounds added; the copy's line at which the second one begins
        self.made, self.made_lines = 0, {}  # the steps noted; a line: (when its newest note was seen, how many: a press has two)
        # the step whose note lets the next round go, and whether it is a button's coming up
        last = first_events[-1] if first_events else None
        self.wait = (last[2], last[3] == "up") if last else None
        self.first_end = last[0] if last else 0.0
        self.shift = None           # the newest round's start, a script second
        self.problem = None

    @property
    def ready(self):
        return self.began is not None

    def second(self, now=None):
        """The script's own second."""
        return None if self.began is None else (time.time() if now is None else now) - self.began

    def attach(self, pid, now, run_second):
        """Whether the runtime has said that it reads the copy."""
        for when, text in self.lines[self.seen:] if self.began is None else ():
            m = PAD_HEAD_RE.match(text)
            if m:
                self.began, self.found_at = when, run_second - (now - when)
                self.followed = FOLLOWED_TEXT in m.group(4)
                if not self.followed:
                    self.problem = "the runtime reads the copy but does not say it follows it: no line added is read"
                break
        return self.ready

    # ---- the lines added

    def append(self, lines):
        """LINES added to the copy in one write; the first one's number. Lines that somebody else has added meanwhile, a push
        made by hand, are counted too: a push is judged by the note of its own line."""
        with open(self.path, "rb+") as f:
            if f.seek(0, os.SEEK_END) != self.length:
                f.seek(self.length)
                more = f.read()
                whole = not more or more.endswith(b"\n")
                others = more.count(b"\n") + (not whole)
                self.count, self.by_others = self.count + others, self.by_others + others
                if not whole:
                    f.write(b"\n")
            first = self.count + 1
            f.seek(0, os.SEEK_END)
            f.write("".join(line + "\n" for line in lines).encode())
            f.flush()
            self.length = f.tell()
        self.count += len(lines)
        self.added += len(lines)
        return first

    def play(self, now, steps):
        """Steps chosen now, [(line, action, words, note[, time])], added to be made at once, or at the time given; the
        copy's line of each."""
        lines = ["%s %s%s%s" % (step[4] if len(step) > 4 and step[4] else "+0", step[1], "".join(" " + w for w in step[2]),
                                "  # " + step[3] if step[3] else "") for step in steps]
        if not lines:
            return []
        first = self.append(lines)
        self.steps_added += len(lines)
        return list(range(first, first + len(lines)))

    def add_round(self, shift):
        """The next round of the second script, from script second SHIFT."""
        self.rounds, self.shift = self.rounds + 1, shift
        lines = round_lines(self.then_raws, shift, self.rounds, self.then["rounds"])
        first = self.append(lines)
        if self.rounds == 2:
            self.later_line = first
        steps = [(first + k, words[1:2] == ["press"]) for k, words in enumerate(
            line.partition("#")[0].split() for line in lines) if words]
        self.steps_added += len(steps)
        self.wait = steps[-1] if steps else (first, False)

    def poll(self, now):
        """The runtime's new notes read; and the next round added once the step waited for is made."""
        if not self.ready:
            return
        new, done = self.lines[self.seen:], None
        self.seen = len(self.lines)
        for when, text in new:
            m = PAD_STEP_RE.match(text)
            if not m:
                continue
            self.made += 1
            line = int(m.group(2))
            self.made_lines[line] = (when, self.made_lines.get(line, (0, 0))[1] + 1)
            if self.wait and line == self.wait[0] and (not self.wait[1] or re.search(r" up( |$)", m.group(3))):
                done = float(m.group(1))        # (the script second it was made at)
        if not self.then or self.rounds >= self.then["rounds"] or \
                self.limit is not None and self.second(now) > self.limit:
            return
        at = self.then["at"] + self.then.get("delay", 0.0)
        if self.rounds == 0 and self.wait is None:
            self.add_round(at)
        elif self.rounds == 0 and done is not None:
            self.add_round(done + max(0.0, at - self.first_end))    # (as far after the first script's end as was planned)
        elif done is not None:
            self.add_round(self.shift + self.then["length"])

    def close(self):
        pass

    def where(self):
        """What the report says of the pad."""
        return {"found at run second": self.found_at, "followed": self.followed, "lines added": self.added,
                "steps added": self.steps_added, "rounds added": self.rounds, "steps made": self.made, "problem": self.problem}
