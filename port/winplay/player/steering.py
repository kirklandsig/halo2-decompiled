"""port/winplay/player/steering.py: steer the move stick in the later levels.

Turn relative to the view, steer around holes and estimate how far the unit walks per gamepad read.
That estimate determines how long to hold the stick."""

import math

from winplay.geometry import angle_change, angles, bearing, flat, frame_to_world
from winplay.player.common import LEVEL_SEARCH_READS, WAY_JUMP
from winplay.player.pushes import held, reads_for, toward
from winplay.player.volume import VolumeAnswer

HOLE_HIGH = 1.2                 # a hole counts for a unit within this of its floor's height
HOLE_COAST = 0.5                # how much further than its push a unit may slide
HOLE_STICK_MIN = 0.1            # minimum move stick deflection for steering around a hole
WALK_RATE_MIN = 0.01            # minimum distance per gamepad read when estimating a walk
RATE_WALKS = 5                  # accepted walks before the current rate replaces the previous estimate
RATE_KEPT = 12                  # recent walks used to estimate distance per read
RATE_SAMPLE_MAX = 0.5           # cap on each accepted distance per gamepad read
RATE_JUMP = 2.0                 # reject rates above this multiple of the estimate, e.g. when the unit is carried


def move_stick_of(steps):
    """Where the first of STEPS puts the move stick, (right, forward), or None where that is another step."""
    action, words, *_ = steps[0] if steps else (None, ())
    return tuple(map(float, words[1:3])) if action == "stick" and words[0] == "left" else None


class Steering:
    """The pushes of the move stick, and what a walk moves the unit in a read."""

    def fresh(self):
        self.holes_passed = 0                   # the pushes turned to pass a hole by, for the report
        self.rates, self.rate_walks = [], 0     # the last walks' sizes per read and the count of accepted walks since reset
        self.rate_best = 0.0                    # distance per read of a free walk, by learn_rate()
        self.rate_known = 0.0                   # the latest established rate, kept across a set back or save

    def _push(self, view, pad, now, second, r, kind, steps, note, notes=1, hold=False, go=False, **extra):
        """Send one push. HOLD keeps the right trigger down. GO leaves the move stick where the steps put it.
        The push ends after NOTES runtime notes for its last step or after the timeout.
        NOTES defaults to one. Use two to wait for a press and its release.
        Reset a held move stick before the next push unless its first step sets that stick."""
        steps, note = self.past_holes(r, steps, note, extra.get("reads"))
        first = self.untrack()
        if hold != self.trigger_may_be_on:
            first.append(("down", ["right-trigger", "1"]) if hold else ("up", ["right-trigger"]))
        if self.left_on and move_stick_of(steps) is None:
            first.append(("stick", ["left", "0", "0"]))
        self.trigger_may_be_on, self.left_on = hold, go
        VolumeAnswer._push(self, view, pad, now, second, r, kind, first + list(steps), note, notes=notes, **extra)

    def past_holes(self, r, steps, note, reads):
        """Return STEPS and NOTE, steering around holes if the first step sets the move stick without an explicit time.
        Turn toward the nearer side of the rim. This applies to fights, retreats and fetches too."""
        holes = self.ways["holes"] if self.ways and not self.ways_off and self.frame is not None else ()
        u = r.get("unit centre") if r and holes else None
        stick = move_stick_of(steps)
        if u is None or stick is None:
            return steps, note
        first_step_has_time = len(steps[0]) > 2
        if first_step_has_time:
            return steps, note
        x, y = stick
        share = math.hypot(x, y)
        if share < HOLE_STICK_MIN:
            return steps, note
        yaw = angles(r["direction"])[1]
        go = was = yaw + math.degrees(math.atan2(-x, y))
        far = self.pace() * (reads or LEVEL_SEARCH_READS) + HOLE_COAST
        for hole in holes:
            *place, rim = hole
            at = frame_to_world(self.frame, place)
            away = flat(u, at)
            if abs(u[2] - at[2]) > HOLE_HIGH or away - rim > far:
                continue
            hole_way = bearing(u, at)
            # NEED is the angle from the hole's centre to a tangent, or a right angle inside the rim.
            side, need = angle_change(go, hole_way), 90.0 if away <= rim else math.degrees(math.asin(rim / away))
            if abs(side) < need:
                go = hole_way - math.copysign(need, side)
        if go == was:
            return steps, note
        self.holes_passed += 1
        return [("stick", ["left"] + toward(angle_change(yaw, go), share))] + list(steps[1:]), \
            "%s, turned %.0f degrees past a hole" % (note, abs(angle_change(was, go)))

    def pace(self):
        """What a walk moves the unit in a read, as far as is known."""
        return max(self.rate_best, self.walk_rate, WALK_RATE_MIN)

    def walk_by(self, view, pad, now, second, r, want, reads, words, jump=None, **extra):
        """Walk for READS gamepad reads, WANT degrees left of the view.
        If JUMP is given, press the jump button that many reads into the walk."""
        steps = held("left", toward(want), reads if jump is None else reads - jump)
        if jump is not None:
            press = ("press", ["a-button", "%dr" % WAY_JUMP])
            steps.insert(1, press + ("+%dr" % jump,) if jump else press)
        self.walks += 1
        self._push(view, pad, now, second, r, "walk", steps, words, reads=reads, **extra)

    def walk_to(self, view, pad, now, second, r, goal, words, least=1, most=LEVEL_SEARCH_READS, **extra):
        """One push straight at GOAL. WORDS say what it is for, with {left} for how far off that is and {reads} for the
        push's length."""
        u = r["unit centre"]
        left = flat(u, goal)
        reads = reads_for(left, self.pace(), most, least)
        self.walk_by(view, pad, now, second, r, angle_change(angles(r["direction"])[1], bearing(u, goal)), reads,
                     words.format(left="%.2f" % left, reads="%d reads" % reads), **extra)

    def gained_on(self, goal, before, after, reads):
        """Return the actual and expected gains in horizontal distance toward GOAL over READS gamepad reads.
        For a free walk, use rate_best with a minimum of WALK_RATE_MIN per read. Cap the expected gain at
        the starting distance to GOAL. Unlike pace(), this estimate ignores walk_rate."""
        away = flat(before, goal)
        return away - flat(after, goal), min(away, reads * max(self.rate_best, WALK_RATE_MIN))

    def learn_rate(self, moved, reads):
        """Update the walking rate from distance MOVED over READS gamepad reads. Return False if the rate is too high.
        After a reset, check the first walks against the previous estimate. With at least three samples, use the
        second highest recent rate so a single blast that pushes the unit forward does not set the pace."""
        rate = moved / max(1, reads)
        known = max(self.rate_best, self.walk_rate) if self.rate_walks >= RATE_WALKS else self.rate_known
        if known > 0.0 and rate > RATE_JUMP * known:
            return False
        self.rate_walks += 1
        self.rates = (self.rates + [min(RATE_SAMPLE_MAX, rate)])[-RATE_KEPT:]
        self.rate_best = sorted(self.rates)[-2 if len(self.rates) > 2 else -1]
        if self.rate_walks >= RATE_WALKS:
            self.rate_known = self.rate_best
        return True

    def forget_rate(self):
        self.rate_best, self.rate_walks, self.rates = 0.0, 0, []
