"""The view outside a fight: pushes of the look stick by the game's own rule for it (look.py)."""
import math

from driver.geometry import bearing, flat, half_turn

EYE = 0.62                  # the eye's height over the unit's foot
LEVEL_WITHIN = 10.0         # degrees up or down that count as there
DOWN = -60.0                # the pitch of a view on the floor, which is drawn in a fraction of the time
QUIET = 9.0                 # with no enemy this near the walk is made with the view on the floor
CALM_FOR = 300              # and no hit for so many ticks
FACE_OFF = 50.0             # degrees off its way at which the walk stops to turn the view


class View:
    """Where the unit looks. s["turn"] is the push of the look stick made last, s["tilt"] a way up or down of several,
    and s["rested"] is set while the view is on the floor."""

    @staticmethod
    def view(fw):
        """The unit's facing as (degrees round, degrees up)."""
        return math.degrees(math.atan2(fw[1], fw[0])), math.degrees(math.atan2(fw[2], math.hypot(fw[0], fw[1]) or 1.0))

    # ---- one push

    def stick_for(self, ex, ey, held=(0.0, 0.0)):
        """The look stick for a push of whole ticks that turns a view ex degrees to the side and ey up at once, each
        axis held so long before: ((x, y), its ticks)."""
        pace = self.ticks_a_second()
        _, seconds = self.look.push(ex, ey, 4.0 / pace, held)
        ticks = max(1, int(math.ceil(seconds * pace - 0.05)))
        v = [math.copysign(self.look.deflection(k, abs(e), ticks / pace, held[k]), e) if abs(e) > 0.05 else 0.0
             for k, e in enumerate((ex, ey))]
        return self.look.stick(-v[0], v[1]), ticks

    def turn_by(self, ex, ey, tick, yaw, pitch):
        """Such a push of the unit's view, as (its line, its ticks); view_turning tells when it is over."""
        stick, ticks = self.stick_for(ex, ey, self.look_held)
        self.s["turn"] = {"t0": tick, "n": ticks, "want": (ex, ey), "from": (yaw, pitch)}
        return "+0 stick right %.3f %.3f" % stick, ticks

    def steer_view(self, ex, ey, ticks, least_up):
        """In a seat, whose vehicle turns the way the view does: the look stick's timed lines for a push that lasts to
        the next sample, so many ticks on."""
        pace = self.running_pace()
        if max(abs(ex), abs(ey)) < 1.5:
            return [(0, "stick right 0 0")]
        v, long = self.look.push(ex if abs(ex) >= 1.0 else 0.0, ey if abs(ey) >= least_up else 0.0,
                                 max(4, ticks) / pace, self.look_held)
        return [(0, "stick right %.3f %.3f" % self.look.stick(-v[0], v[1])), (long * pace, "stick right 0 0")]

    def turn_view(self, ex, ey, tick, yaw, pitch):
        """That push, sent."""
        line, ticks = self.turn_by(ex, ey, tick, yaw, pitch)
        self.send([line, "+%dt stick right 0 0" % ticks])

    def view_turning(self, tick, yaw, pitch):
        """Whether the push made last goes on still; once it is over the log tells what it turned."""
        turn = self.s.get("turn")
        if turn and turn["t0"] <= tick < turn["t0"] + turn["n"] + 2:
            return True
        self.s.pop("turn", None)
        if turn and turn["t0"] <= tick:     # (else one of a later game time, the level set back since)
            self.log(
                "t%d the view turned %+.1f degrees to the side and %+.1f up in %d ticks (wanted %+.1f and %+.1f)" % (
                tick, half_turn(yaw - turn["from"][0]), pitch - turn["from"][1], turn["n"], *turn["want"]))
        return False

    # ---- up and down

    def tilt(self, want, fw, tick):
        """The view up or down to about the pitch want, in five pushes at the most. True while it turns."""
        s = self.s
        yaw, pitch = self.view(fw)
        t = s.get("tilt")
        if t and t["t0"] > tick:            # (of a later game time)
            t = s.pop("tilt") and None
        if t and tick < t["t0"] + t["n"] + 2:
            return True
        if abs(pitch - want) <= LEVEL_WITHIN or t and t["k"] >= 5:
            if t:
                s.pop("tilt")
                self.log("t%d the view tilted from %.0f to %.0f degrees (wanted %.0f) in %d ticks and %d pushes" % (
                    tick, t["from"], pitch, want, tick - t["since"], t["k"]))
            return False
        self.turn_view(0.0, want - pitch, tick, yaw, pitch)
        s["tilt"] = {"t0": tick, "n": s.pop("turn")["n"], "from": t["from"] if t else pitch, "since": t["since"]
                     if t else tick, "k": t["k"] + 1 if t else 1}
        return True

    def rest(self, fw, tick):
        """In a long stand the view goes down to the floor, for speed, once nothing has hit the unit for a while."""
        s = self.s
        if tick - s.get("hit_at", -10000) > CALM_FOR and (not s.get("rested") or s.get("tilt")):
            s["rested"] = True
            return self.tilt(DOWN, fw, tick)
        return False

    def quiet(self, pos, fw, tick):
        """The first goals' walk with the view on the floor while no enemy is within QUIET (a third more to go down),
        level again otherwise. True while the view turns: the walk waits for it."""
        s = self.s
        if s.get("team") is None or self.past(self.o["face"]):
            return not self.risen(fw, tick)
        near = min([math.dist(a[3], pos) for a in self.foes()] or [1e9])
        if near > QUIET * (1.0 if s.get("rested") else 1.33) and tick - s.get("hit_at", -10000) > CALM_FOR:
            return tick - s.get("rose", -1000) > 100 and self.rest(fw, tick)
        if s.get("rested"):
            s["rose"] = tick
        return not self.risen(fw, tick)

    def risen(self, fw, tick):
        """The view level again after a stand, or when something else left it 45 degrees or more up or down: True once
        it is, or never was off."""
        if self.s.get("rested") or self.s.get("tilt") or abs(self.view(fw)[1]) >= 45.0:
            if self.tilt(0.0, fw, tick):
                return False
            self.s.pop("rested", None)
        return True

    # ---- toward something

    def face(self, target, pos, fw, tick, close=False):
        """Before a push of the walk, from the goal the face option names on: the view the way the walk goes, by three
        pushes at the most. With close, before a jump, to within 5 degrees, by six: the game reads no stick so little to
        the side as would make up for the rest. True while it turns."""
        s = self.s
        if not self.past(self.o["face"]):
            return False
        if 0 <= tick - s.get("moving_at", -1000) <= 25 and not close:
            return False                    # (it is on an enemy)
        if close:
            s["aligning"] = tick
        yaw, pitch = self.view(fw)
        if self.view_turning(tick, yaw, pitch):
            return True
        err = half_turn(bearing(pos, target) - yaw)
        if abs(err) < (5.0 if close else FACE_OFF) and abs(pitch) < 20.0 or flat(target, pos) < 0.5 or \
                s.get("faced", 0) >= (6 if close else 3):
            s["faced"] = 0
            return False
        s["faced"] = s.get("faced", 0) + 1
        self.turn_view(err, -pitch, tick, yaw, pitch)
        return True

    def look_to(self, place, pos, fw, tick, most=5.0):
        """The view from the eye to a place, both ways, where it is most degrees or more off it: True while it turns."""
        self.s["aligning"] = tick
        yaw, pitch = self.s.get("view") or self.view(fw)
        if self.view_turning(tick, yaw, pitch):
            return True
        ex = half_turn(bearing(pos, place) - yaw)
        ey = math.degrees(math.atan2(place[2] - pos[2] - EYE, max(flat(place, pos), 0.1))) - pitch
        if max(abs(ex), abs(ey)) < most:
            return False
        self.later_stop()                   # (a walk that goes on would bend with the view)
        self.turn_view(ex, ey, tick, yaw, pitch)
        return True

    def look_at(self, place, pos, fw, tick, most=12.0):
        """The level view to the side toward a place, where it is most degrees or more off it: True while it turns."""
        if not self.risen(fw, tick):
            return True
        self.s["aligning"] = tick
        yaw, pitch = self.view(fw)
        if self.view_turning(tick, yaw, pitch):
            return True
        err = half_turn(bearing(pos, place) - yaw)
        if abs(err) < most:
            return False
        self.later_stop()                   # (a walk that goes on would bend with the view)
        self.turn_view(err, 0.0, tick, yaw, pitch)
        return True
