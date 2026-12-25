"""port/winplay/player/movers.py: the vehicles that would run the unit over, and the edges it must not step off.

Each vehicle's way and speed come from its last two places. One that will pass too near too soon is stepped aside from. On
the stretches the way file calls "edges" there is nothing beside the floor, so there no step goes where the unit has not
been."""

import math

from winplay.geometry import angles, bearing, flat, frame_to_world, off, off_leg
from winplay.player.common import (
    FOOTING, LEVEL_VITALS_EVERY, MOVER_EVERY, MOVER_FAR, MOVER_FAST, MOVER_HIGH, MOVER_WARY, WAY_HIGH)
from winplay.player.pushes import reads_for

BLIND_JUMP_UP = 0.15            # beside an edge a held push jumps only at a place this much higher than the unit
MOVER_WIDE, MOVER_SOON, MOVER_OLD = 1.8, 2.0, 1.0   # stepped aside from: it passes this near, in so many seconds; the age of a read
# on a way it dashes over the unit is on the move itself, and steps aside cost it more than the vehicles do: only from one that
# comes this near this soon; and on along the way, unless that goes this many degrees against the step
DASH_WIDE, DASH_SOON, DASH_AGAINST = 1.1, 1.3, 150.0
DODGE_STEP, DODGE_READS, DODGES_KEPT = 1.2, 10, 60


class Movers:
    """The vehicles near the unit, and its steps aside."""

    def fresh(self):
        self.movers = {}                        # by index: a vehicle's newest place, way and speed
        self.dodges, self.dodged = [], 0        # the notes of the steps aside, and how many there were

    def note_movers(self, second):
        """The way and the speed of each vehicle, whoever is in it: an ally's runs a unit over too."""
        got = {}
        for o in self.others:
            if o["kind"] != 1:
                continue
            m = self.movers.get(o["index"])
            if m is not None and second - m["second"] < 0.5 * MOVER_EVERY:
                got[o["index"]] = m
                continue
            v = [0.0, 0.0]
            if m is not None and second - m["second"] <= MOVER_OLD + LEVEL_VITALS_EVERY and \
                    flat(o["at"], m["at"]) <= MOVER_FAR:
                v = [(o["at"][k] - m["at"][k]) / (second - m["second"]) for k in (0, 1)]
            got[o["index"]] = {"second": second, "at": o["at"], "v": v, "speed": (v[0] ** 2 + v[1] ** 2) ** 0.5,
                               "away": o["distance"], "peace": o["peace"]}
        self.movers = got

    def wary(self, second):
        """Whether a fast vehicle is within MOVER_WARY of the unit."""
        return any(m["speed"] >= MOVER_FAST and m["away"] <= MOVER_WARY and second - m["second"] <= MOVER_OLD
                   for m in self.movers.values())

    def own_speed(self):
        """The unit's own way a second, from its last places; (0, 0) when they are too near or too far apart in time."""
        got = [q for q in self.vital_recent if q.get("centre") is not None]
        for q in reversed(got[:-1]):
            t = got[-1]["second"] - q["second"]
            if t >= 0.4:
                return [(got[-1]["centre"][k] - q["centre"][k]) / t for k in (0, 1)] if t <= 1.5 else [0.0, 0.0]
        return [0.0, 0.0]

    def coming(self, u, second, wide=MOVER_WIDE, soon=MOVER_SOON, own=(0.0, 0.0)):
        """The first vehicle that will pass within WIDE of the unit at U in SOON seconds, OWN being the unit's own way a
        second: (seconds until then, how far the unit is from its line, above 0 to its left, the vehicle); or None."""
        first = None
        for m in self.movers.values():
            if m["speed"] < MOVER_FAST or second - m["second"] > MOVER_OLD or abs(m["at"][2] - u[2]) > MOVER_HIGH:
                continue
            late = second - m["second"]
            dx, dy = (u[k] - m["at"][k] - m["v"][k] * late for k in (0, 1))
            vx, vy = (m["v"][k] - own[k] for k in (0, 1))
            fast = max(1e-3, math.hypot(vx, vy))
            when = (dx * vx + dy * vy) / fast ** 2
            aside = (vx * dy - vy * dx) / fast
            if 0.0 < when <= soon and abs(aside) < wide and (first is None or when < first[0]):
                first = (when, aside, m)
        return first

    def by_edges(self):
        """The volumes of the way file's "edges" lines while the unit is on the way to one of them or stands after it."""
        edges = self.rules("edges")
        now_for = self.target[1] if self.target is not None else self.passed[-1][1] if self.passed else None
        return edges if now_for in edges or self.kept is not None and self.kept["volume"] in edges else ()

    def blind_jump(self, u, goal):
        """Whether a push at GOAL that gained nothing may be made again with a jump: not on a stretch of an "edges" line,
        unless GOAL is higher than the unit at U: a jump can set it on a sill, and the next push takes it over. The jumps
        that the way file asks for are none of these."""
        return not self.by_edges() or goal[2] - u[2] > BLIND_JUMP_UP

    def footing(self, u, degrees, far):
        """Whether FAR from U toward DEGREES there is floor as far as the unit knows: within FOOTING of its own track or of
        the way file's legs. Always so but on the stretches of an "edges" line."""
        edges = self.by_edges()
        if not edges or self.frame is None:
            return True
        p = [u[0] + far * math.cos(math.radians(degrees)), u[1] + far * math.sin(math.radians(degrees)), u[2]]
        lines = [[q["at"] for q in self.track]] + [
            [frame_to_world(self.frame, q) for q in self.ways["ways"].get(v, ())] for v in edges]
        return any(abs(u[2] - a[2]) <= WAY_HIGH and off_leg(p, a, b) <= FOOTING for line in lines for a, b in zip(line, line[1:]))

    def dodge_step(self, view, pad, now, second, r):
        """One push out of a coming vehicle's way; False when none is needed, or there is nowhere to step."""
        u, v, k = r.get("unit centre"), self.vital, self.kept
        if u is None or v is None or not self.movers or self.riding(u, second):
            return False
        place = k["places"][k["at"]] if k is not None and k["at"] < len(k["places"]) else None
        dash = place is not None and k["runs"][k["at"]] == "dash" and self.running()
        wide, own = (DASH_WIDE, self.own_speed()) if dash else (MOVER_WIDE, (0.0, 0.0))
        coming = self.coming(u, second, wide, DASH_SOON if dash else MOVER_SOON, own)
        if coming is None:
            return False
        when, aside, m = coming
        left = aside > 0.0
        if abs(aside) < 0.3 and place is not None:
            # (right before it: to the side the way goes on)
            left = m["v"][0] * (place[1] - u[1]) - m["v"][1] * (place[0] - u[0]) > 0.0
        side = math.degrees(math.atan2(m["v"][1] - own[1], m["v"][0] - own[0])) + (90.0 if left else -90.0)
        if dash:
            on = bearing(u, place)
            turned = off(on, side)
            side = side if abs(turned) > DASH_AGAINST else on + 0.5 * turned
        side = next((s for s in (side, side + 180.0) if self.footing(u, s, DODGE_STEP)), None)
        if side is None:
            return False
        far = max(DODGE_STEP, wide + 0.2 - (abs(aside) if left == (aside > 0.0) else -abs(aside)))
        reads = reads_for(far, self.pace(), DODGE_READS, 3)
        note = {"run second": round(second, 1), "place": v["place"], "speed": round(m["speed"], 1),
                "away": round(flat(u, m["at"]), 1), "seconds": round(when, 1), "aside": round(aside, 2),
                "peace": m["peace"], "after": None}
        self.dodged += 1
        if len(self.dodges) < DODGES_KEPT:
            self.dodges.append(note)
        self.walk_by(view, pad, now, second, r, off(angles(r["direction"])[1], side), reads,
                     "the level: aside, %d reads, from a vehicle %.1f away that comes at %.1f a second (%.1f s, %.1f to the "
                     "side)" % (reads, note["away"], m["speed"], when, abs(aside)), retreat=note, quick=True, dodge=note)
        return True
