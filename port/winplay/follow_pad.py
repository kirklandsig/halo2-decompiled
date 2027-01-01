"""port/winplay/follow_pad.py: the gamepad played by port/runtime's own script reader, to whose script lines are added as the
run goes (--pad follow).

With FOLLOW_SETTING the reader checks the file several times a second and resumes at the end of the last complete line.
An action gives one step, a press two. A "+" time on the first action in a new batch counts from when the reader reads
the batch. On later actions it counts from the previous action. The harness writes nothing into the running process.
The runtime sends pad input through the game's own gamepad code. A drop sends no input. It cancels pending
steps from earlier lines for that pad and stops its focus command. It keeps the release of a press already made.
The rounds of a second script
(--then) are added one at a time, each after the previous round's last action line is noted, and the answers' steps as
they choose them."""

import collections
import os
import re
import time

from winplay.pad_notes import PAD_LINE_PATTERN, PAD_STEP_RE
from winplay.pad_scripts import line_words, round_lines
from winplay.paths import ROOT

FOLLOW_SETTING = "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW"
SCRIPT_SOURCE = os.path.join(ROOT, "port", "runtime", "gamepad_script.c")
PAD_HEAD_RE = re.compile(PAD_LINE_PATTERN + r"(.*): (\d+) lines?, (\d+) steps?; a gamepad in the first port(?P<details>.*)$")
FOLLOWED_TEXT = "; the file is followed"


def follow_known(path=SCRIPT_SOURCE):
    """Whether port/runtime's script reader can follow its file: its source has the setting's name."""
    try:
        with open(path) as f:
            return FOLLOW_SETTING in f.read()
    except OSError:
        return False


# a line of the copy the runtime has made: when its newest note was seen, and how many it has
Made = collections.namedtuple("Made", "at notes")


def made_again(made, at):
    """The Made of a line with one more note, seen at AT; MADE: the one before, or None."""
    return Made(at, (made.notes if made else 0) + 1)


class FollowPad:
    """Append actions and rounds to the run's script copy at PATH.
    LINES supplies the run's log as it grows, including the runtime's notes of completed steps.
    FIRST_EVENTS holds the first script's steps. THEN holds the second script's plan and THEN_RAWS its lines.
    Stop adding rounds once the current script time exceeds LIMIT. A round added earlier can start after LIMIT."""

    def __init__(self, path, lines, first_events, then=None, then_raws=(), limit=None):
        self.path, self.lines, self.then, self.then_raws, self.limit = path, lines, then, list(then_raws), limit
        with open(path) as f:
            self.count = sum(1 for _ in f)  # the copy's lines so far
        self.length = os.path.getsize(path)     # and its bytes, after the last write
        self.seen = 0               # the run's lines looked at
        self.began, self.found_at = None, None  # when the runtime said it reads the copy: time.time(), and a run second
        self.followed = None        # whether it said that it follows it
        self.added, self.actions_added = 0, 0  # lines we add and how many of them are actions
        self.rounds, self.later_line = 0, None  # the rounds added; the copy's line at which the second one begins
        self.notes_seen, self.made_lines = 0, {}  # the notes with a line number; a line: (when its newest note was seen, how many)
        # the step whose note lets the next round go, and whether it is a button's coming up
        ends, _, line, what, *_ = first_events[-1] if first_events else (0.0, None, None, None)
        self.wait = (line, what == "up") if first_events else None
        self.first_end = ends
        self.shift = None           # the newest round's start, a script second
        self.problem = None

    @property
    def ready(self):
        return self.began is not None

    def second(self, now=None):
        """Seconds since the harness saw the script header, or None before then."""
        return None if self.began is None else (time.time() if now is None else now) - self.began

    def read_script_header(self, now, run_second):
        """Whether the runtime has said that it reads the copy."""
        if self.ready:
            return True
        for when, text in self.lines[self.seen:]:
            m = PAD_HEAD_RE.match(text)
            if m:
                self.began, self.found_at = when, run_second - (now - when)
                self.followed = FOLLOWED_TEXT in m.group("details")
                if not self.followed:
                    self.problem = "the runtime reads the copy but does not say it follows it: no line added is read"
                break
        return self.ready

    # ---- the lines added

    def append(self, lines):
        """LINES added to the copy in one write; the first one's number. Lines that somebody else has added meanwhile are
        counted too, and an unfinished one gets its end of line. The player counts notes on the push's last line.
        A press needs two. If too few arrive, the player treats the push as over once more than PUSH_LOST
        seconds have passed since it began."""
        with open(self.path, "rb+") as f:
            if f.seek(0, os.SEEK_END) != self.length:
                f.seek(self.length)
                more = f.read()
                whole = not more or more.endswith(b"\n")
                self.count += more.count(b"\n") + (not whole)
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
        """Append STEPS and return their line numbers in the script copy.
        Each step is (line, action, words, note[, time]). Ignore the supplied line numbers and NOW.
        Use the supplied time or "+0". A leading relative time counts from when the runtime reads the batch."""
        lines = []
        for _, action, words, note, *given in steps:
            when, = given or (None,)
            lines.append("%s %s%s%s" % (when or "+0", action, "".join(" " + w for w in words), "  # " + note if note else ""))
        if not lines:
            return []
        first = self.append(lines)
        self.actions_added += len(lines)
        return list(range(first, first + len(lines)))

    def add_round(self, shift):
        """Append the next round of the second script. Add SHIFT to absolute times given in seconds.
        A leading relative time counts from when the runtime reads the batch.
        Wait for the runtime's note for the last action line before adding another round.
        For a final press, wait for its release even when the line specifies a pad number."""
        self.rounds, self.shift = self.rounds + 1, shift
        lines = round_lines(self.then_raws, shift, self.rounds, self.then["rounds"])
        first = self.append(lines)
        if self.rounds == 2:
            self.later_line = first
        self.wait = (first, False)
        for k, (words, _) in enumerate(map(line_words, lines)):
            if not words:
                continue
            action = words[3] if words[1] == "pad" else words[1]
            self.actions_added += 1
            self.wait = (first + k, action == "press")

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
            self.notes_seen += 1
            second, number, action = m.groups()
            line = int(number)
            self.made_lines[line] = made_again(self.made_lines.get(line), when)
            waited, by_release = self.wait or (None, None)
            if line == waited and (not by_release or re.search(r" up( |$)", action)):
                done = float(second)        # (the script second it was made at)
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

    def where(self):
        """What the report says of the pad."""
        return {"found at run second": self.found_at, "followed": self.followed, "lines added": self.added,
                "actions added": self.actions_added, "rounds added": self.rounds, "step notes": self.notes_seen,
                "problem": self.problem}
