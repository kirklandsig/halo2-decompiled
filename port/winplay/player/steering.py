"""port/winplay/player/steering.py: how the player of the later levels moves: the pushes of the move stick, whichever way the
view points, past the holes in a floor; and the size of a walk, by which their length is chosen."""

import math

from winplay.geometry import angles, bearing, flat, frame_to_world, off
from winplay.player.common import LEVEL_SEARCH_READS, WAY_JUMP
from winplay.player.pushes import held, reads_for, toward
from winplay.player.volume import VolumeAnswer

HOLE_HIGH = 1.2                 # a hole counts for a unit within this of its floor's height
HOLE_COAST = 0.5                # how much further than its push a unit may slide
RATE_WALKS = 5                  # walks before a walk's size is checked against the largest so far
RATE_KEPT = 12                  # the walks its size is taken from
RATE_JUMP = 2.0                 # a walk so many times the largest one's size is none: the unit was carried or set back


class Steering:
    """The pushes of the move stick, and what a walk moves the unit in a read."""

    def fresh(self):
        self.holes_passed = 0                   # the pushes turned to pass a hole by, for the report
        self.rates, self.rate_walks = [], 0     # the last walks' sizes, a read each; how many walks they come from
        self.rate_best = 0.0                    # a free walk's size
        self.rate_known = 0.0                   # and that before the last set back or save

    def _push(self, view, pad, now, second, r, kind, steps, note, notes=1, hold=False, go=False, **extra):
        """One push. HOLD: the trigger is held through it and on until the next push says otherwise; GO: so is the move
        stick, as its steps left it. Any other push lets both go first."""
        steps, note = self.past_holes(r, steps, note, extra.get("reads"))
        first = self.untrack()
        if hold != self.trigger_on:
            first.append(("down", ["right-trigger", "1"]) if hold else ("up", ["right-trigger"]))
        if self.left_on and not (steps and steps[0][0] == "stick" and steps[0][1][0] == "left"):
            first.append(("stick", ["left", "0", "0"]))
        self.trigger_on, self.left_on = hold, go
        VolumeAnswer._push(self, view, pad, now, second, r, kind, first + list(steps), note, notes=notes, **extra)

    def past_holes(self, r, steps, note, reads):
        """STEPS and their NOTE, the move stick turned when its push would lead the unit into one of the way file's holes: by
        the hole's rim, on the side the push is nearer to. A push of a fight, a retreat or a fetch goes straight, and nothing
        else tells it of a hole."""
        holes = self.ways["holes"] if self.ways and not self.ways_off and self.frame is not None else ()
        u = r.get("unit centre") if r and holes else None
        if u is None or not steps or steps[0][0] != "stick" or len(steps[0]) > 2 or steps[0][1][0] != "left":
            return steps, note
        x, y = float(steps[0][1][1]), float(steps[0][1][2])
        share = math.hypot(x, y)
        if share < 0.1:
            return steps, note
        yaw = angles(r["direction"])[1]
        go = was = yaw + math.degrees(math.atan2(-x, y))
        far = self.pace() * (reads or LEVEL_SEARCH_READS) + HOLE_COAST
        for hole in holes:
            at, rim = frame_to_world(self.frame, hole[:3]), hole[3]
            away = flat(u, at)
            if abs(u[2] - at[2]) > HOLE_HIGH or away - rim > far:
                continue
            hole_way = bearing(u, at)
            side, need = off(go, hole_way), 90.0 if away <= rim else math.degrees(math.asin(rim / away))
            if abs(side) < need:
                go = hole_way - math.copysign(need, side)
        if go == was:
            return steps, note
        self.holes_passed += 1
        return [("stick", ["left"] + toward(off(yaw, go), share))] + list(steps[1:]), \
            "%s, turned %.0f degrees past a hole" % (note, abs(off(was, go)))

    def pace(self):
        """What a walk moves the unit in a read, as far as is known."""
        return max(self.rate_best, self.walk_rate, 0.01)

    def walk_by(self, view, pad, now, second, r, want, reads, words, jump=None, **extra):
        """One push of the move stick for READS reads, WANT degrees left of the view's way; JUMP: a jump so many reads after
        its start."""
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
        self.walk_by(view, pad, now, second, r, off(angles(r["direction"])[1], bearing(u, goal)), reads,
                     words.format(left="%.2f" % left, reads="%d reads" % reads), **extra)

    def gained_on(self, goal, before, after, reads):
        """(how much nearer a push of READS reads came to GOAL, how much a free walk would have)"""
        away = flat(before, goal)
        return away - flat(after, goal), min(away, reads * max(self.rate_best, 0.01))

    def learn_rate(self, moved, reads):
        """A walk of READS reads moved the unit MOVED; whether that says something of a walk's size. The second largest of
        the last ones is taken: one walk may have been helped on by a blast. One far beyond any before is no walk at all, and
        the first ones after a set back or a save are checked by the size known before."""
        rate = moved / max(1, reads)
        known = max(self.rate_best, self.walk_rate) if self.rate_walks >= RATE_WALKS else self.rate_known
        if known > 0.0 and rate > RATE_JUMP * known:
            return False
        self.rate_walks += 1
        self.rates = (self.rates + [min(0.5, rate)])[-RATE_KEPT:]
        self.rate_best = sorted(self.rates)[-2 if len(self.rates) > 2 else -1]
        if self.rate_walks >= RATE_WALKS:
            self.rate_known = self.rate_best
        return True

    def forget_rate(self):
        self.rate_best, self.rate_walks, self.rates = 0.0, 0, []
