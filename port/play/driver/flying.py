"""In a flying vehicle's seat: along a line of places in the air, the move stick ahead and the view on the line."""
import math

from driver.boarding import ON_FOOT, WALKED
from driver.geometry import bearing, flat, half_turn
from driver.levels import level6, level7
from driver.look import LET_GO

LEAD = 9.0                  # how far ahead on the line the view is
MIN_FLIGHT_SPEED = 0.02     # world units per tick while pushing forward
STANDS_FOR, BACK_FOR = 60, 45               # slow ticks before reversing and ticks in reverse
OUT_AGAIN = 60              # ticks from one press to get out to the next


def reverse_if_stalled(flight, tick, ticks, moved, ahead):
    """Count slow ticks under forward thrust and return True when the aircraft starts reversing."""
    # The interval that ends when the stick goes forward again can include time in reverse.
    forward = ahead > 0 and tick - ticks >= flight["back"]
    flight["slow"] = flight["slow"] + ticks if forward and moved < MIN_FLIGHT_SPEED * ticks else 0
    if flight["slow"] >= STANDS_FOR:
        flight["slow"], flight["back"] = 0, tick + BACK_FOR
        return True
    return False


class Flying:
    """A flight's state: "line" its places, "i" the one it goes to, "tick" and "last" when and where it was last seen,
    "slow" the slow ticks counted toward a reversal, "back" the tick until which it goes backward, "out" the tick of
    the last press to get out. In the seventh level "sag" is the signed distance to aim below the line, "stood" the
    tick of its last stall, and "away" the tick until which it heads for an earlier place."""

    # ---- for every flight

    @staticmethod
    def along(line, i, pos, ahead):
        """Return a point ahead of the nearest point on the segment from i - 1 to i.
        Follow the path for ahead units and stop at its end. A segment with identical endpoints
        counts as one unit of distance. At i equal to zero, the first unit stays at the first point."""
        a, b = line[max(0, i - 1)], line[i]
        long = math.dist(a, b) or 1.0
        at = max(0.0, min(long, sum((p - q) * (e - q) for p, q, e in zip(pos, a, b)) / long)) + ahead
        while at > long and i < len(line) - 1:
            at, i = at - long, i + 1
            a, b = line[i - 1], line[i]
            long = math.dist(a, b) or 1.0
        at = min(at, long) / long
        return tuple(q + at * (e - q) for q, e in zip(a, b))

    @staticmethod
    def is_past(line, i, pos):
        """Whether pos projects to or past the line's place i, seen from the one before it."""
        a, b = line[i - 1], line[i]
        return sum((p - q) * (e - q) for p, q, e in zip(pos, a, b)) >= math.dist(a, b) ** 2

    def begin_flight(self, seconds, tick, pos, line, i):
        """The state of a flight that begins toward the line's place i: whatever the unit did on foot is over."""
        self.forget(ON_FOOT + WALKED + ("later_way", "later_take"))
        self.fight_end(tick, "in a vehicle")
        self.reset_walk()
        self.log("%.1f s t%d: in the flying vehicle at %s, to place %d of %d" % (
            seconds, tick, self.where(pos), i + 1, len(line)))
        return {"line": line, "handle": self.s["seat"]["handle"], "i": i, "t0": tick, "tick": tick, "last": pos,
                "slow": 0, "back": -1, "out": -1000, "said": -1000}

    def flight_goes_on(self, r, line, tick):
        return r and r["line"] == line and r["tick"] <= tick and r["handle"] == self.s["seat"]["handle"]

    def lands(self, tick, pos, r):
        """Over the landing: out of the seat."""
        if tick - r["out"] >= OUT_AGAIN:
            r["out"] = tick
            self.log("t%d over the landing at %s: out of the vehicle" % (tick, self.where(pos)))
            self.press_seat_action()

    def steer(self, tick, pos, r, to, speed, ticks, moved):
        """Turn toward the next point and allow forward thrust within 70 degrees of its bearing.
        Return True on the sample that starts a reversal after a stall."""
        yaw, pitch = self.s.get("view") or self.view(self.s["facing"])
        side = half_turn(bearing(pos, to) - yaw)
        up = math.degrees(math.atan2(to[2] - pos[2], max(flat(to, pos), 0.5))) - pitch
        ahead = 0.0 if abs(side) > 70.0 else speed
        stands = reverse_if_stalled(r, tick, ticks, moved, ahead)
        if stands:
            self.log("t%d it stands at %s, %+.0f and %+.0f degrees to turn: back" % (tick, self.where(pos), side, up))
        lines = [(0, "stick left 0 %.2f" % (-1.0 if r["back"] > tick else ahead)), (50, "stick left 0 0")]
        self.send_timed(lines + self.steer_view(*(max(-60.0, min(60.0, e)) for e in (side, up)), ticks, 2.0),
                        self.running_pace(), {})
        if tick - r["said"] >= 60:
            r["said"] = tick
            self.log("t%d flying at %s: %.2f a tick, to place %d of %d, the view %+.0f and %+.0f degrees off" % (
                tick, self.where(pos), moved / ticks, r["i"] + 1, len(r["line"]), side, up))
        return stands

    # ---- the sixth and the seventh level's

    def peeked(self):
        """Whether the sixth level's flight has reached the x and y limits used to estimate entry into volume 80
        by the current tick. The driver uses this to wait for global 27."""
        return 0 <= (self.s.get("newest_tick") or 0) - self.s.get("peek6", 1 << 30)

    def fly(self, seconds, tick, pos):
        """Handle one sample of flight on levels six and seven. Return True while the unit occupies seat zero
        at goal board6, fly6, 4053, scene7 or fly7. Otherwise clear any previous flight and return False.
        If the scene puts the unit in the seat before goal 4053 counts as passed, starting the flight
        completes both 4053 and scene7."""
        s, goal, seat = self.s, self.goal, self.s.get("seat")
        if not seat or seat["seat"] != 0 or goal not in ("board6", "fly6") + level7.IN_FLIGHT:
            self.flight_over(seconds, tick, pos)
            return False
        if goal in level7.IN_FLIGHT:
            line, places = level7.FLIGHT, range(len(level7.FLIGHT))
        else:
            if abs(pos[0]) < 47.0 and pos[1] > 100.5 and not self.peeked():
                s["peek6"] = tick
                self.log("%.1f s t%d: in volume 80 at %s: its waits are on, and back" % (
                    seconds, tick, self.where(pos)))
            line, places = level6.FLIGHT, range(len(level6.FLIGHT))
            if not s["globals"].get(27):    # (there by the first five places, back by the rest: whether it has been there says which half to begin on)
                line = level6.LOOK_ROUND
                places = range(len(level6.FLIGHT) - 2, len(line)) if self.peeked() else range(5)
        r = s.get("fly")
        if not self.flight_goes_on(r, line, tick):
            r = s["fly"] = self.begin_flight(seconds, tick, pos, line,
                                             min(places, key=lambda k: math.dist(pos, line[k])))
            if goal == 4053:
                self.passed(seconds, tick, pos, "after the unit entered volume 53, the scene put it in the flying vehicle")
            if goal in ("board6", 4053, "scene7"):
                self.passed(seconds, tick, pos, "in the vehicle's seat")
        ticks, moved, s["in_flight"] = tick - r["tick"], math.dist(pos, r["last"]), tick
        if ticks:
            r["tick"], r["last"] = tick, pos
            if line is level7.FLIGHT:
                self.fly_line(seconds, tick, pos, r, ticks, moved)
            else:
                self.fly_places(tick, pos, r, ticks, moved)
        return True

    def flight_over(self, seconds, tick, pos):
        """Out of the vehicle, if the unit was in one: what it walked before is no way back."""
        r = self.s.pop("fly", None)
        if not r:
            return
        self.send(LET_GO)
        self.reset_walk()
        self.forget(WALKED)
        self.log("%.1f s t%d: out of the vehicle at %s after %d ticks in the air" % (
            seconds, tick, self.where(pos), tick - r["t0"]))

    def fly_places(self, tick, pos, r, ticks, moved):
        """Fly from point to point on level six. Slow down only on the approach to the last two points.
        On the return to the hall, slow down within 20 units of the current point.
        On the flight to the landing, slow down only in the last 12 units of the route
        because about twenty enemies fire at the vehicle there."""
        line, last = r["line"], len(r["line"]) - 1
        while r["i"] < last and math.dist(pos, line[r["i"]]) < (6.0 if r["i"] < last - 1 else 4.0):
            r["i"] += 1
        to = line[r["i"]]
        far = math.dist(pos, to)
        if r["i"] == last and (far < 2.0 or flat(pos, to) < 3.0 and pos[2] < to[2] + 1.1):
            self.lands(tick, pos, r)
            return
        if line == level6.FLIGHT:
            left, slow, slower = far + (math.dist(to, line[last]) if r["i"] < last else 0.0), 12.0, 6.0
        else:
            left, slow, slower = far, 20.0, 8.0
        self.steer(tick, pos, r, to, 1.0 if left > slow or r["i"] < last - 1 else 0.6 if left > slower else 0.35,
                   ticks, moved)

    def fly_line(self, seconds, tick, pos, r, ticks, moved):
        """Follow the seventh level's flight path between its waypoints and into the hall.
        The vehicle drifts in height. Accumulate the difference from the path's height and aim
        lower when the vehicle stays too high or higher when it stays too low.
        Fly at full speed into the hall because the vehicle climbs at low speed."""
        line, last = r["line"], len(r["line"]) - 1
        if pos[0] > 104.5 and abs(pos[1]) < 10.0 and 23.2 < pos[2] < 36.0:
            self.passed(seconds, tick, pos, "in volume 54, the hall: a scene takes the unit out of the vehicle")
            return
        while r["i"] < last and (math.dist(pos, line[r["i"]]) < (6.0 if r["i"] < last - 1 else 4.0) or r["i"] and
                                 self.is_past(line, r["i"], pos)):
            r["i"] += 1
        _, _, height = self.along(line, r["i"], pos, 0.0)
        r["sag"] = max(-6.0, min(14.0, r.get("sag", 0.0) + 0.012 * ticks * (pos[2] - height)))
        x, y, z = self.along(line, r["i"], pos, LEAD)
        to = line[max(0, r["i"] - 2)] if r.get("away", -1) > tick else (x, y, z - r["sag"])
        if self.steer(tick, pos, r, to, 1.0, ticks, moved):
            if 0 <= tick - r.get("stood", -1000) < 400:         # (twice in 400 ticks: to a place before, and in again)
                r["away"], r["i"] = tick + 300, max(1, r["i"] - 1)
            r["stood"] = tick
