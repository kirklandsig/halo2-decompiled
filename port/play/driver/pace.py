"""The game's pace: how often the driver looks, and what it does about a view that is slow to draw."""
import os

# between two samples of a fight: the game's ticks, and the seconds at the most
FIGHT_TICKS, FIGHT_MOST = 4.0, 0.4
# and of a walk with no enemy near: a sample stops the game, and a walk needs few
CALM_TICKS, CALM_MOST = 10.0, 1.0
SLOW = 2.5                                  # under so many ticks a second over 20 seconds the view is turned away


class Pace:
    """The run's own clock against the game's ticks: s["pace"] holds the last samples of 20 seconds as (second,
    tick)."""

    def sample_rate(self, tick):
        """The sampler's interval: closer in a fight, for 150 ticks after a hit, and while an enemy near sees the unit;
        never closer than the run's own."""
        every = getattr(self.sampler, "every", None)
        if not every:
            return
        s, now = self.s, tick or 0
        busy = (s.get("fight") or {}).get("on") or any(
            0 <= now - s.get(k, -10000) <= long for k, long in (("hit_at", 150), ("tilt_at", 30), ("seen_at", 150)))
        ticks, most = (FIGHT_TICKS if s.get("pace") else 0.0, FIGHT_MOST) if busy else (CALM_TICKS, CALM_MOST)
        self.sampler.every = max(s.setdefault("every", every), min(most, ticks / self.ticks_a_second()))

    def ticks_a_second(self):
        """The game's pace over the last four seconds of the run or over the last one, the quicker of the two, so that a
        stall is soon forgotten; 8 where it is not known."""
        kept, got = self.s.get("pace") or (), []
        for back in (4.0, 1.0):
            h = [x for x in kept if x[0] >= kept[-1][0] - back]
            if len(h) >= 2 and h[-1][0] - h[0][0] >= 0.5 and h[-1][1] > h[0][1]:
                got.append((h[-1][1] - h[0][1]) / (h[-1][0] - h[0][0]))
        return max(got) if got else 8.0

    def running_pace(self):
        """The pace while the game runs, for the aim: over the last six steps from sample to sample that were no
        stall; 8 at the least."""
        h = (self.s.get("pace") or ())[-24:]
        steps = [(b[0] - a[0], b[1] - a[1]) for a, b in zip(h, h[1:])]
        steps = [(t, n) for t, n in steps if 0.0 < t < 1.0 and n > 3.0 * t][-6:]
        return max(8.0, sum(n for _, n in steps) / sum(t for t, _ in steps)) if steps else self.ticks_a_second()

    def held_still(self):
        """For the status line: how long link.py's sampler has held the game still since the last one."""
        held = getattr(getattr(self, "sampler", None), "held", None)
        if held is None:
            return ""
        # (a level's beginning clears what the driver keeps: its first status line has no stretch to tell of)
        since, self.s["held_told"] = self.s.get("held_told", len(held)), len(held)
        new = held[since:]
        return "; held still by %d samples for %.2f s, the longest %.2f" % (len(new), sum(new), max(new)) if new else ""

    # ---- a slow view

    def pace(self, seconds, tick, pos=None, fw=None):
        """The pace noted; and a view that costs the graphics device seconds a frame turned away to the right, at most
        once every 30 seconds and in no fight. True when it was."""
        s = self.s
        h = s.setdefault("pace", [])
        if h and tick < h[-1][1]:
            del h[:]                        # (set back: ticks lost are no slow view)
        h.append((seconds, tick))
        while h and h[0][0] < seconds - 20.0:
            h.pop(0)
        if len(h) < 5 or seconds - h[0][0] < 15.0 or (s.get("fight") or {}).get("on"):
            return False
        rate = (tick - h[0][1]) / (seconds - h[0][0])
        # (a view on the floor, or kept the way the walk goes, is given up only for a crawl)
        low = 1.0 if s.get("rested") or self.past(self.o["face"]) else SLOW
        if not 0.0 <= rate < low or seconds - s.get("pace_turned", -1e9) < 30.0 or \
                not self.slow_view(seconds, tick, rate, pos, fw):
            return False
        s["pace_turned"] = seconds
        self.send(["+0 stick right 0.75 0", "+12t stick right 0 0"])
        self.log("%.1f s t%d: the game's pace is %.1f ticks a second: the view turned away to the right" % (
            seconds, tick, rate))
        return True

    def slow_view(self, seconds, tick, rate, pos, fw):
        """Before a slow view is turned away, to the log: its place and direction, and how busy the run's threads
        were over 20 seconds of it, whether the drawing works all that time or waits for a processor. True once that
        is told, or cannot be."""
        s, was = self.s, self.s.get("slow")
        if was and seconds - was["at"] > 60.0:
            was = s.pop("slow") and None
        if was is None:
            now = self.thread_times() if self.pid else None
            if not now or pos is None:
                return True
            s["slow"] = {"at": seconds, "times": now}
            self.log("%.1f s t%d: a slow view, %.1f ticks a second: at world (%.2f %.2f %.2f), facing %.1f degrees "
                     "round, %.1f up; its threads' times are read again in 20 s" % (
                         (seconds, tick, rate) + tuple(pos) + self.view(fw)))
            return False
        if seconds - was["at"] < 20.0:
            return False
        s.pop("slow")
        now, long = self.thread_times() or {}, seconds - was["at"]
        rows = sorted(((now[k][0] - was["times"][k][0], now[k][1] - was["times"][k][1]) for k in now
                       if k in was["times"]), reverse=True)
        busy = [r for r in rows if r[0] + r[1] > 0.02 * long]
        self.log("%.1f s: over %.1f s of it %d of %d threads were busy; together they ran %.1f s and waited %.1f s for "
                 "a processor; the busiest (ran, waited): %s" % (seconds, long, len(busy), len(rows),
                                                                 sum(r[0] for r in rows), sum(r[1] for r in rows),
                                                                 ", ".join("%.1f %.1f" % r for r in busy[:6])))
        return True

    def thread_times(self):
        """{thread: (seconds it ran, seconds it was ready and had no processor)} of the run's process, from the kernel's
        schedstat files, or None."""
        got = {}
        try:
            folder = "/proc/%d/task" % self.pid
            for name in os.listdir(folder):
                with open(os.path.join(folder, name, "schedstat")) as f:
                    ran, waited = f.read().split()[:2]
                got[name] = int(ran) * 1e-9, int(waited) * 1e-9
        except (OSError, TypeError, ValueError):
            return got or None
        return got
