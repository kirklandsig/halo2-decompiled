"""port/winplay/player/pushes.py: what every answer that walks the player has in common: the newest read of the camera, one
push of a stick at a time, and the wait until that push is over.

A push is a few of the game's reads long ("+3r": three reads after the line before). At faster frame rates each read
counts as two game ticks. The runtime writes a line as it makes a step. A while after the last one of a push the camera
shows what came of it."""

import math

from winplay.watched import WATCH_IDLE
from winplay.player.common import PUSH_LOST

SETTLE = 0.6            # default wait in seconds after a push ends. judge_push() waits at least two frames.


def toward(degrees, share=1.0):
    """Return the stick's horizontal and vertical settings as strings.
    DEGREES measures the angle to the left of straight ahead. For the move stick, straight ahead
    follows the view. SHARE scales the stick's deflection."""
    a = math.radians(degrees)
    return ["%.2f" % (-math.sin(a) * share), "%.2f" % (math.cos(a) * share)]


def held(stick, words, reads):
    """The steps of a stick held for so many of the game's reads: "left", the move stick, or "right", the look stick."""
    return [("stick", [stick] + words), ("stick", [stick, "0", "0"], "+%dr" % reads)]


def release_sticks():
    """Return the steps to center the move stick and then the look stick."""
    return [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])]


def reads_for(way, rate, most, least=1):
    """The reads a push takes for WAY at RATE a read."""
    return max(least, min(most, int(round(way / rate))))


class Pushes:
    """The base of the answers: cols has the watch column of each role, the camera's "point" and "direction" among them.
    A subclass supplies cols and two methods. read(samples, after) gives its newest read not older than AFTER, or None.
    judge(view, push, r, second) learns from the read R what the push did."""

    keeper = None               # view_keeper.ViewKeeper: which reads are the player's own view
    # The push that is out: {"kind", "line", "notes", "began", "ended", "before", "note", ...}. "line" is its last line in the
    # script. "notes" is how many of the runtime's notes on that line end it: 1 for a stick, 2 for a press, down and up.
    # "before" is the read it began from, and "note" its words for the report.
    push = None

    def own_view(self, k):
        """Whether the camera of sample K is the player's own."""
        return self.keeper is None or self.keeper.ok(k)

    def newest_read(self, samples, after, needed):
        """The newest read with the camera on (not idle) and every role of NEEDED, not older than AFTER: {role: value,
        "second", "values"}; None when there is none."""
        if self.keeper is not None:
            self.keeper.update(samples)
        for k in range(len(samples) - 1, -1, -1):
            second, values = samples[k]
            if after is not None and second < after:
                return None
            r = dict((role, values[i]) for role, i in self.cols.items())
            if r["point"] is None or r["direction"] is None or [r["point"], r["direction"]] == list(WATCH_IDLE) or \
                    not self.own_view(k) or any(r.get(role) is None for role in needed):
                continue
            r["second"], r["values"] = second, values
            return r
        return None

    def push_ended(self, pad, now, second, settle):
        """Whether the push that is out is over, and SETTLE seconds have gone since. One whose end the runtime has not noted
        is taken to be over after PUSH_LOST seconds."""
        p = self.push
        if p["ended"] is None:
            made = pad.made_lines.get(p["line"])
            if made and made.notes >= p["notes"]:
                p["ended"] = second - max(0.0, now - made.at)
            elif second - p["began"] > PUSH_LOST:
                p["ended"] = second
            else:
                return False
        return second >= p["ended"] + settle

    def push_seen(self, samples, second, settle, newest):
        """The read an ended push is judged by: one from after it, or the newest there is when none comes; None before."""
        ended = self.push["ended"] + settle
        r = self.read(samples, ended)
        return newest if r is None and second >= ended + PUSH_LOST else r

    def judge_push(self, view, pad, now, second, samples, newest):
        """The push that is out judged once its end can be seen: (it, the read it was judged by), or None before that."""
        settle = max(SETTLE, 2.0 * view.frame_time)
        if not self.push_ended(pad, now, second, settle):
            return None
        r = self.push_seen(samples, second, settle, newest)
        if r is None:
            return None
        p, self.push = self.push, None
        self.judge(view, p, r, second)
        return p, r
