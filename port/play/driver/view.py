"""The view outside a fight: pushes of the look stick by the game's own rule for it (look.py).

Start with View.quiet for when to look down and View.face for when to turn toward the next step.
View.stick_for converts a turn in degrees to a stick position and a duration."""
import math

from driver.geometry import bearing, flat, half_turn

EYE = 0.62                  # the eye's height over the unit's foot
PITCH_WITHIN = 10.0         # degrees off the wanted pitch, level or DOWN, that count as there
TILT_LIMIT = 5              # pushes toward the wanted pitch
MIN_LOOK_TICKS = 4          # shortest push for turning or steering
TURN_ROUNDING_TICKS = 0.05  # round down this close to a whole tick
TURN_SETTLE_TICKS = 2       # wait after releasing the stick before measuring the turn
DOWN = -60.0                # the pitch of a view on the floor, which is drawn in a fraction of the time
QUIET = 9.0                 # enemy distance for keeping the view down on the early walks
CALM_FOR = 300              # and no hit for so many ticks
FACE_OFF = 50.0             # degrees off its way at which the walk stops to turn the view


def look_lines(stick, ticks):
    """Return the timed commands to push the look stick and release it after the given number of ticks."""
    return [(0, "stick right %.3f %.3f" % stick), (ticks, "stick right 0 0")]


class View:
    """Where the unit looks. s["turn"] is the push of the look stick made last, s["tilt"] a way up or down of several,
    and s["rested"] marks a rest from the start of lowering the view until it rises or a fight begins."""

    @staticmethod
    def view(fw):
        """The unit's facing as (degrees round, degrees up)."""
        return math.degrees(math.atan2(fw[1], fw[0])), math.degrees(math.atan2(fw[2], math.hypot(fw[0], fw[1]) or 1.0))

    # ---- one push

    def stick_for(self, ex, ey, held=(0.0, 0.0)):
        """Return ((stick x, stick y), whole ticks) for a turn of ex degrees sideways and ey degrees up.
        held gives the seconds each axis has already been held."""
        pace = self.ticks_a_second()
        ex, ey = (0.0 if math.isnan(angle) else angle for angle in (ex, ey))
        seconds = self.look.push_seconds(ex, ey, MIN_LOOK_TICKS / pace, held)
        ticks = max(1, math.ceil(seconds * pace - TURN_ROUNDING_TICKS))
        # Solve for both axes only after rounding, which can shorten the turn.
        side, up = self.look.deflections(ex, ey, ticks / pace, held)
        return self.look.stick(-side, up), ticks

    def turn_by(self, ex, ey, tick, yaw, pitch):
        """Record the requested turn and return its stick command and duration in ticks without sending it."""
        stick, ticks = self.stick_for(ex, ey, self.look_held)
        self.s["turn"] = {"t0": tick, "n": ticks, "want": (ex, ey), "from": (yaw, pitch)}
        return "+0 stick right %.3f %.3f" % stick, ticks

    def steer_view(self, ex, ey, ticks, least_up):
        """Return (tick offset, command) pairs for steering a vehicle with the look stick.
        Ignore pitch errors below least_up degrees. Allow at least ticks ticks for a turn."""
        pace = self.running_pace()
        if max(abs(ex), abs(ey)) < 1.5:
            return [(0, "stick right 0 0")]
        v, push_seconds = self.look.push(ex if abs(ex) >= 1.0 else 0.0, ey if abs(ey) >= least_up else 0.0,
                                         max(MIN_LOOK_TICKS, ticks) / pace, self.look_held)
        return look_lines(self.look.stick(-v[0], v[1]), push_seconds * pace)

    def turn_view(self, ex, ey, tick, yaw, pitch):
        """Send the turn command and schedule the stick's release."""
        line, ticks = self.turn_by(ex, ey, tick, yaw, pitch)
        self.send([line, "+%dt stick right 0 0" % ticks])

    def view_turning(self, tick, yaw, pitch):
        """Return True during the last push and the two ticks allowed for the view to settle.
        Then clear the turn and log how far the view turned. If the game has gone back to a tick
        before the push began, clear the turn without logging it."""
        turn = self.s.get("turn")
        if turn and turn["t0"] <= tick < turn["t0"] + turn["n"] + TURN_SETTLE_TICKS:
            return True
        self.s.pop("turn", None)
        if turn and turn["t0"] <= tick:     # (else one of a later game time, the level set back since)
            yaw_then, pitch_then = turn["from"]
            self.log(
                "t%d the view turned %+.1f degrees to the side and %+.1f up in %d ticks (wanted %+.1f and %+.1f)" % (
                tick, half_turn(yaw - yaw_then), pitch - pitch_then, turn["n"], *turn["want"]))
        return False

    # ---- up and down

    def tilt(self, want, fw, tick):
        """The view up or down to about the pitch want, in five pushes at most. True while it turns."""
        s = self.s
        yaw, pitch = self.view(fw)
        tilt = s.get("tilt")
        if tilt and tilt["t0"] > tick:      # (of a later game time)
            s.pop("tilt")
            tilt = None
        if tilt and tick < tilt["t0"] + tilt["n"] + TURN_SETTLE_TICKS:
            return True
        pushes = tilt["k"] if tilt else 0
        if abs(pitch - want) <= PITCH_WITHIN or pushes >= TILT_LIMIT:
            if tilt:
                s.pop("tilt")
                self.log("t%d the view tilted from %.0f to %.0f degrees (wanted %.0f) in %d ticks and %d pushes" % (
                    tick, tilt["from"], pitch, want, tick - tilt["since"], pushes))
            return False
        self.turn_view(0.0, want - pitch, tick, yaw, pitch)
        s["tilt"] = {"t0": tick, "n": s.pop("turn")["n"], "from": tilt["from"] if tilt else pitch,
                     "since": tilt["since"] if tilt else tick, "k": pushes + 1}
        return True

    def rest(self, fw, tick):
        """Lower the view to the floor for speed once the unit has gone a while without a hit.
        Return True while the view is tilting."""
        s = self.s
        if tick - s.get("hit_at", -10000) > CALM_FOR and (not s.get("rested") or s.get("tilt")):
            s["rested"] = True
            return self.tilt(DOWN, fw, tick)
        return False

    def quiet(self, pos, fw, tick):
        """On early walks with the team known, keep the view down while no enemy is within QUIET and more
        than CALM_FOR ticks have passed since the last hit. Otherwise let risen check the pitch.
        To lower it again, require 1.33 times the distance and more than 100 ticks since s["rose"].
        Update that tick while leveling the view after a rest when an enemy is near or a hit was recent.
        True while the view turns: the walk waits for it."""
        s = self.s
        if s.get("team") is None or self.past(self.o["face"]):
            return not self.risen(fw, tick)
        near = min((math.dist(a.place, pos) for a in self.foes()), default=1e9)
        if near > QUIET * (1.0 if s.get("rested") else 1.33) and tick - s.get("hit_at", -10000) > CALM_FOR:
            return tick - s.get("rose", -1000) > 100 and self.rest(fw, tick)
        if s.get("rested"):
            s["rose"] = tick
        return not self.risen(fw, tick)

    def risen(self, fw, tick):
        """Level the view after a rest, an unfinished tilt or a pitch of at least 45 degrees either way.
        Return True when the walk can continue."""
        if self.s.get("rested") or self.s.get("tilt") or abs(self.view(fw)[1]) >= 45.0:
            if self.tilt(0.0, fw, tick):
                return False
            self.s.pop("rested", None)
        return True

    # ---- toward something

    def face(self, target, pos, fw, tick, close=False):
        """From the configured face goal onward, turn toward the next step in up to three pushes.
        Before a jump, close allows six pushes to get within 5 degrees for the run-up.
        Return True while the walk must wait."""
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
        """Aim from eye height at place in both yaw and pitch. Return True while turning.
        Both errors must be below most degrees to finish."""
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
        """Level the view if risen calls for it, then turn horizontally toward place. Return True while turning.
        Stop when the yaw error is below most degrees."""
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
