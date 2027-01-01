"""port/winplay/player/spiral.py: the walk after the look tests aims for a square spiral. The turns are timed
and the walk lengths repeat after the last pair."""

from winplay.geometry import distance

WALK_LEGS = (4, 4, 8, 8, 12, 12, 16, 16, 20, 20, 24, 24)   # base seconds per walk, scaled by the answer pace
WALK_TURN = 0.5                 # base seconds to hold the look stick fully right after each walk


class Spiral:
    """Track the walks and the turns between them.
    Each push has "kind" and "ends". A walk also has "began"."""

    def fresh(self):
        self.begin_spiral()

    def begin_spiral(self):
        """Reset the walk count so the spiral starts with its first leg at startup and after a restore."""
        self.leg = 0                # the walks so far

    def spiral(self, pad, now, second, samples):
        """Advance the spiral by one poll: end the walk or the turn whose time is up, or begin the next walk."""
        p = self.push
        if p is None:
            if second >= self.next_at:
                self._step(pad, now, [("stick", ["left", "0", "1"])], "walk %d of the spiral" % (self.leg + 1))
                self.push = {"kind": "walk", "began": second, "ends": second + WALK_LEGS[self.leg % len(WALK_LEGS)] * self.pace}
        elif second < p["ends"]:
            return
        elif p["kind"] == "turn":
            self._step(pad, now, [("stick", ["right", "0", "0"])], "the turn's end")
            self.push, self.next_at = None, second
        else:
            self.end_walk(pad, now, second, samples)

    def end_walk(self, pad, now, second, samples):
        """The end of a walk, and the turn after it."""
        p = self.push
        self._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "1", "0"])],
                   "a turn right after walk %d" % (self.leg + 1))
        got = self.window(samples, p["began"], second)
        self.rows.append({"run second": round(p["began"], 1), "phase": "walk", "what": "walk %d, %g s" % (
            self.leg + 1, p["ends"] - p["began"]), "answered": None, "up-down change": None,
            "moved": round(max(distance(got[0].point, read.point) for read in got), 2) if got else None})
        self.leg += 1
        self.push = {"kind": "turn", "ends": second + max(WALK_TURN * self.pace, self.frame_time)}
