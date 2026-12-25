"""The aim: at every sample one push of the look stick, on both axes at once, to where the target will be, by the
game's own rule (look.py)."""
import math

from driver.geometry import bearing, flat, half_turn

# seconds from a sample to the stick's move, until the runtime's notes tell: the sample's own stop, and the script's
# reading
LAG = 0.15
# the game's ticks from a step of the script to the first turn of the view that a sample shows
FRAMES = 1.0
LEAST = 3.0                 # the ticks a push lasts at the least
CONE = 8.0                  # degrees from a target within which the game's aim help slows the view
MIDDLE = 0.25               # a target's middle over its place, against the eye's height


class Aim:
    """What the pushes before tell is kept with the fight's state: "aim" the last push, "seen" the last sample, "speed"
    how the target and the unit move, "slow" what the aim help leaves of the view's speed on each axis, "turned" what
    was asked for and what came of it."""

    def felt_after(self, pace):
        """Seconds from a sample until the push it sends turns the view."""
        return self.s.get("lag", LAG) + max(0.0, FRAMES) / pace

    def aim(self, f, a, pos, yaw, pitch):
        """The look stick for this sample, as (its x and y, the push's seconds, the degrees the view
        is off the target now)."""
        now, pace = self.now, self.running_pace()

        def off(target, eye):
            return (half_turn(bearing(eye, target) - yaw),
                    math.degrees(math.atan2(target[2] - eye[2] - MIDDLE, max(flat(target, eye), 0.3))) - pitch)
        err, speed = off(a[3], pos), self.speeds(f, now, a, pos)
        lag, more, held, slow = self.push_before(f, now, yaw, pitch, err, pace)
        v, long, near = (0.0, 0.0), LEAST / pace, False
        for _ in range(2):                  # (how far ahead to aim depends on how long the push takes)
            ahead = min(0.5, lag + long) * min(1.0, flat(a[3], pos) / 1.5)
            there = [x + ahead * u for x, u in zip(tuple(a[3]) + tuple(pos), speed)]
            if f.get("moves"):
                there[3:5] = [x + u for x, u in zip(there[3:5], self.drift(f["moves"], now, now + ahead))]
            ex, ey = off(there[:3], there[3:])
            want = half_turn(ex - more[0]), ey - more[1]
            near = max(abs(want[0]), abs(want[1])) <= CONE
            v, long = self.look.push(*(math.copysign(max(0.0, abs(e) - CONE) + min(abs(e), CONE) / slow[k], e)
                                       for k, e in enumerate(want)),
                                     LEAST / pace, held)
        f["aim"] = {"at": now, "v": v, "long": long, "held": held, "view": (yaw, pitch), "more": more, "near": near}
        return (*self.look.stick(-v[0], v[1]), long, err)

    @staticmethod
    def speeds(f, now, a, pos):
        """How the target and the unit move, three numbers a second each, smoothed over the samples at this target. The
        unit's own are left out in a fight: its side steps turn round before the push is over, and are taken from the
        steps themselves (drift)."""
        last, f["seen"] = f.get("seen"), (now, a[0], a[3], pos)
        if not last or last[1] != a[0]:
            f["speed"] = (0.0,) * 6
        elif 0.02 < now - last[0] < 1.0:
            step = [(b - c) / (now - last[0]) for b, c in zip(tuple(a[3]) + tuple(pos),
                                                              tuple(last[2]) + tuple(last[3]))]
            if f.get("on"):
                step[3:] = (0.0,) * 3
            if max(abs(v) for v in step) < 8.0:
                f["speed"] = tuple(0.5 * u + 0.5 * v for u, v in zip(f["speed"], step))
        return f["speed"]

    @staticmethod
    def drift(moves, since, to):
        """Where the feet go between two times by the steps told (each from its time on until the
        next one's), as (x, y)."""
        x = y = 0.0
        for k, (at, vx, vy) in enumerate(moves):
            long = min(to, moves[k + 1][0] if k + 1 < len(moves) else to) - max(since, at)
            if long > 0.0:
                x, y = x + long * vx, y + long * vy
        return x, y

    def push_before(self, f, now, yaw, pitch, err, pace):
        """What there is to know of the push before this one: (seconds until this one is felt, degrees that
        one still turns the view until then, how long each axis will have been held, what the aim help
        leaves of the view's speed)."""
        was, made = f.get("aim"), self.s.get("made", {})
        more, held, slow = (0.0, 0.0), tuple(self.look_held), f.get("slow") or (self.look.near,) * 2
        first, last = (made.get(n) for n in was["lines"]) if was and "lines" in was else (None, None)
        if first is not None:
            self.s["lag"] = 0.9 * self.s.get("lag", LAG) + 0.1 * min(0.5, max(0.0, first - was["at"]))
        # (a step made is read by the game's next frame, and that frame's turn is seen after it)
        frame = FRAMES / pace
        lag = self.s.get("lag", LAG) + frame
        if was and 0.0 < now - was["at"] < 1.0:
            begins = first + frame if first is not None else max(was["at"] + lag, now if "lines" in was else 0.0)
            ends = last + frame if last is not None else begins + was["long"]
            left = min(now + lag, ends) - max(now, begins)
            if left > 0.0:
                more, held = self.still_turns(was["v"], left, held, err, slow)
            slow = self.slowed(f, was, min(now, ends) - begins, half_turn(yaw - was["view"][0]),
                               pitch - was["view"][1], slow)
        f["slow"] = slow
        return lag, more, held, slow

    def slowed(self, f, was, ran, side, up, slow):
        """What the aim help leaves of the view's speed on each axis, from what the push before turned in the time it
        ran. One push tells little: a frame more or less of it is a quarter."""
        slow = list(slow)
        for k, turned in enumerate((side, up)):
            v = was["v"][k]
            if not v or ran <= 0.0:
                continue
            due, did = self.look.turn(k, v, ran, was["held"][k]), math.copysign(1.0, v) * (turned - was["more"][k])
            if due >= 3.0:
                f.setdefault("turned", []).append((k, due, did))
            if due >= 1.5 and was["near"]:
                slow[k] = min(1.1, max(0.3, 0.85 * slow[k] + 0.15 * did / due))
        return tuple(slow)

    def still_turns(self, v, seconds, held, err, slow):
        """What a push under way turns the view in the seconds left to it, in steps of a hundredth, and slower while the
        target is within the cone: (degrees on each axis, how long each has been held after it)."""
        got, held, n = [0.0, 0.0], list(held), max(1, int(seconds * 100.0 + 0.5))
        for _ in range(n):
            near = max(abs(err[0] - got[0]), abs(err[1] - got[1])) <= CONE
            for k in (0, 1):
                if v[k]:
                    got[k] += math.copysign(self.look.turn(k, v[k], seconds / n, held[k]),
                                            v[k]) * (slow[k] if near else 1.0)
                    held[k] = held[k] + seconds / n if abs(v[k]) >= self.look.threshold else 0.0
        return tuple(got), tuple(held)

    @staticmethod
    def stood(f, tick):
        """Whether the game has not run since the aim's last push. (It stands for seconds where a new group comes
        in, and its next frame turns the view by the stick over all of that time: the push made last is let go
        meanwhile, by its seconds.)"""
        same, f["aim_tick"] = f.get("aim_tick") == tick, tick
        return same

    def send_timed(self, lines, pace, f):
        """Lines given with the ticks from now they are due at, sent in seconds after a drop of what still waits. The
        numbers of the look push's line and of its end's are kept with the aim, for when the runtime made them."""
        at, out = 0.0, ["+0 drop"]
        for k, line in sorted(lines, key=lambda l: l[0]):
            out.append("+0 " + line if k <= at else "+%.3f %s" % ((k - at) / pace, line))
            at = max(at, k)
        last, looks = self.send(out), [i for i, l in enumerate(out) if " stick right " in l]
        if last is not None and len(looks) == 2 and f.get("aim"):
            f["aim"]["lines"] = tuple(last - (len(out) - 1 - i) for i in looks)

    @staticmethod
    def aim_held(f):
        """For the log: how much of what the rule says the pushes turned the view, the middle one of each axis."""
        turned, words = f.pop("turned", None) or [], []
        for k, name in enumerate(("to the side", "up")):
            got = sorted(did / due for axis, due, did in turned if axis == k)
            words.append("%s %s of %d" % (name, "%.2f" % got[len(got) // 2] if got else "-", len(got)))
        return "of the turn asked for came " + ", ".join(words) + "; on the target in %d samples" % f.pop("aimed", 0)
