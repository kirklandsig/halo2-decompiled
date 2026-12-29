"""The game's pace: how often the driver looks, and what it does about a view that is slow to draw."""
import collections
import os

TICKS_PER_SECOND = 30.0     # game time, independent of how fast the run advances
# Target game ticks between fight samples and the limit in seconds. The run's minimum interval takes precedence.
FIGHT_TICKS, FIGHT_MOST = 4.0, 0.4
# and of a walk with no enemy near: a sample can stop the game, and a walk needs few
CALM_TICKS, CALM_MOST = 10.0, 1.0
SLOW = 2.5                                  # usual threshold in ticks per second for turning away from a slow view

PaceSample = collections.namedtuple("PaceSample", "second tick")


class Pace:
    """The run's own clock against the game's ticks: s["pace_samples"] holds the PaceSamples of the last 20 seconds."""

    def sample_rate(self, tick):
        """Sample more often during fights and runs, for 150 ticks after a hit or a nearby enemy sees the unit,
        and for 30 ticks after the vehicle tilts or slows at a hazard. Keep the run's minimum interval."""
        every = getattr(self.sampler, "every", None)
        if not every:
            return
        s, now = self.s, tick or 0
        busy = (s.get("fight") or {}).get("on") or "rush" in s or any(
            0 <= now - s.get(k, -10000) <= long for k, long in (("hit_at", 150), ("tips_at", 30), ("seen_at", 150)))
        ticks, most = (FIGHT_TICKS if s.get("pace_samples") else 0.0, FIGHT_MOST) if busy else (CALM_TICKS, CALM_MOST)
        self.sampler.every = max(s.setdefault("least_interval", every), min(most, ticks / self.ticks_a_second()))

    def ticks_a_second(self):
        """Return the faster of the one-second and four-second tick rates so a stall soon stops affecting the
        estimate. Use 8 ticks per second if neither rate is available."""
        kept, got = self.s.get("pace_samples") or (), []
        for back in (4.0, 1.0):
            samples = [x for x in kept if x.second >= kept[-1].second - back]
            if len(samples) >= 2 and samples[-1].second - samples[0].second >= 0.5 and samples[-1].tick > samples[0].tick:
                got.append((samples[-1].tick - samples[0].tick) / (samples[-1].second - samples[0].second))
        return max(got) if got else 8.0

    def running_pace(self):
        """Estimate ticks per second for aiming from the last 24 samples.
        Use the last six intervals shorter than a second with a rate above 3 ticks per second.
        Use at least 8 for that estimate. If no interval qualifies, use ticks_a_second()."""
        samples = (self.s.get("pace_samples") or ())[-24:]
        steps = [(b[0] - a[0], b[1] - a[1]) for a, b in zip(samples, samples[1:])]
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
        """Record the tick rate and return True if the driver turns right to leave a slow view.
        Allow one turn every 30 seconds outside fights."""
        s = self.s
        samples = s.setdefault("pace_samples", [])
        if samples and tick < samples[-1].tick:
            del samples[:]                  # A restore moves the game clock back. Start a fresh estimate.
        samples.append(PaceSample(seconds, tick))
        while samples and samples[0].second < seconds - 20.0:
            samples.pop(0)

        if len(samples) < 5 or seconds - samples[0].second < 15.0 or (s.get("fight") or {}).get("on"):
            return False
        rate = (tick - samples[0].tick) / (seconds - samples[0].second)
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
        """Log the slow view and compare thread run and wait times at least 20 seconds apart.
        Return False while collecting the readings, True when done or when measurement is unavailable."""
        s, was = self.s, self.s.get("slow")
        if was and seconds - was["at"] > 60.0:
            s.pop("slow")
            was = None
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
        rows = sorted((tuple(a - b for a, b in zip(now[k], was["times"][k])) for k in now if k in was["times"]), reverse=True)
        busy = [(ran, waited) for ran, waited in rows if ran + waited > 0.02 * long]
        self.log("%.1f s: over %.1f s of it %d of %d threads were busy; together they ran %.1f s and waited %.1f s for "
                 "a processor; the busiest (ran, waited): %s" % (seconds, long, len(busy), len(rows),
                                                                 sum(ran for ran, _ in rows), sum(waited for _, waited in rows),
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
