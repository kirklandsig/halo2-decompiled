"""port/winplay/player/movers.py: the vehicles that would run the unit over, and the edges it must not step off.

Estimate each vehicle's velocity from its last two positions and dodge close passes.
On stretches marked "edges", check proposed steps against the unit's track and the ways in the file."""

import math

from winplay.geometry import angle_change, angles, bearing, flat, off_leg
from winplay.player.common import (
    FOOTING, LEVEL_VITALS_EVERY, MOVER_EVERY, MOVER_FAR, MOVER_FAST, MOVER_HIGH, MOVER_WARY, WAY_HIGH)
from winplay.player.pushes import reads_for
from winplay.player.riding import OBJECT_VEHICLE

BLIND_JUMP_UP = 0.15            # beside an edge a held push jumps only at a place this much higher than the unit
# Clearance, seconds to closest approach and maximum reading age in seconds for wary() and coming().
MOVER_WIDE, MOVER_SOON, MOVER_OLD = 1.8, 2.0, 1.0
# During a dash, dodge only closer, more imminent passes. Turn halfway toward the dodge direction
# unless it differs from the way ahead by more than DASH_AGAINST degrees.
DASH_WIDE, DASH_SOON, DASH_AGAINST = 1.1, 1.3, 150.0
VELOCITY_MIN_AGE, VELOCITY_MAX_AGE = 0.4, 1.5   # seconds between the two positions used to estimate the unit's speed
DODGE_MIN_READS = 3             # shortest dodge push in gamepad reads
DODGE_MARGIN = 0.2              # extra distance beyond the required clearance
DODGE_HEAD_ON = 0.3             # below this clearance, dodge to the side the route takes
# The shortest step aside, the most reads of its push, and how many notes of such steps the report keeps.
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
            if o["kind"] != OBJECT_VEHICLE:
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

    def own_velocity(self):
        """Estimate the unit's horizontal velocity [vx, vy] from positions 0.4 to 1.5 seconds apart.
        Return [0.0, 0.0] without a suitable pair."""
        got = [q for q in self.vital_recent if q.get("centre") is not None]
        for q in reversed(got[:-1]):
            t = got[-1]["second"] - q["second"]
            if t >= VELOCITY_MIN_AGE:
                if t <= VELOCITY_MAX_AGE:
                    return [(got[-1]["centre"][k] - q["centre"][k]) / t for k in (0, 1)]
                break
        return [0.0, 0.0]

    def coming(self, u, second, wide=MOVER_WIDE, soon=MOVER_SOON, own=(0.0, 0.0)):
        """Find the earliest close pass within SOON seconds and WIDE of the unit at U.
        OWN is the unit's horizontal velocity. Return (seconds to closest approach, signed clearance,
        vehicle), or None. Clearance is positive to the left of the vehicle's relative path."""
        first = None
        for m in self.movers.values():
            if m["speed"] < MOVER_FAST or second - m["second"] > MOVER_OLD or abs(m["at"][2] - u[2]) > MOVER_HIGH:
                continue
            # Project the vehicle to the present before comparing the two velocities.
            age = second - m["second"]
            dx, dy = (u[k] - m["at"][k] - m["v"][k] * age for k in (0, 1))
            vx, vy = (m["v"][k] - own[k] for k in (0, 1))
            fast = max(1e-3, math.hypot(vx, vy))
            when = (dx * vx + dy * vy) / fast ** 2
            aside = (vx * dy - vy * dx) / fast
            if 0.0 < when <= soon and abs(aside) < wide and (first is None or when < first[0]):
                first = (when, aside, m)
        return first

    def by_edges(self):
        """Return the marked volumes if the target or the current way leads to one of them.
        With no target, check the last passed volume in its place. Otherwise return an empty tuple."""
        edges = self.rules("edges")
        _, now_for = self.target or (None, self.last_passed())
        return edges if now_for in edges or self.current_way is not None and self.current_way["volume"] in edges else ()

    def blind_jump(self, u, goal):
        """May a blocked push toward GOAL be retried with a jump?
        Near an edge, only if GOAL is more than BLIND_JUMP_UP higher. A jump on the level can land on a sill,
        and the next push takes the unit over it.
        Jumps specified in the way file have their own rules."""
        return not self.by_edges() or goal[2] - u[2] > BLIND_JUMP_UP

    def footing(self, u, degrees, far):
        """Whether the unit knows of floor FAR from U toward DEGREES.
        Return True away from marked edges or without a frame. Otherwise require a leg of the track or a marked
        way within FOOTING horizontally. Its start must be within WAY_HIGH of the unit's height."""
        edges = self.by_edges()
        if not edges or self.frame is None:
            return True
        p = [u[0] + far * math.cos(math.radians(degrees)), u[1] + far * math.sin(math.radians(degrees)), u[2]]
        lines = [[q["at"] for q in self.track]] + [self.way_places(v) for v in edges]
        return any(abs(u[2] - a[2]) <= WAY_HIGH and off_leg(p, a, b) <= FOOTING
                   for line in lines for a, b in zip(line, line[1:]))

    def dodge_step(self, view, pad, now, second, r):
        """One push out of a coming vehicle's way; False when none is needed, or there is nowhere to step."""
        u, v, k = r.get("unit centre"), self.vital, self.current_way
        if u is None or v is None or not self.movers or self.riding(u, second):
            return False
        place = k["places"][k["at"]] if k is not None and k["at"] < len(k["places"]) else None
        dash = place is not None and k["runs"][k["at"]] == "dash" and self.running()
        wide, own = (DASH_WIDE, self.own_velocity()) if dash else (MOVER_WIDE, (0.0, 0.0))
        coming = self.coming(u, second, wide, DASH_SOON if dash else MOVER_SOON, own)
        if coming is None:
            return False
        when, aside, m = coming
        left = aside > 0.0
        if abs(aside) < DODGE_HEAD_ON and place is not None:
            # (right before it: to the side the way goes on)
            left = m["v"][0] * (place[1] - u[1]) - m["v"][1] * (place[0] - u[0]) > 0.0
        side = math.degrees(math.atan2(m["v"][1] - own[1], m["v"][0] - own[0])) + (90.0 if left else -90.0)
        if dash:
            on = bearing(u, place)
            turned = angle_change(on, side)
            side = side if abs(turned) > DASH_AGAINST else on + 0.5 * turned
        side = next((s for s in (side, side + 180.0) if self.footing(u, s, DODGE_STEP)), None)
        if side is None:
            return False
        clearance = aside if left else -aside
        far = max(DODGE_STEP, wide + DODGE_MARGIN - clearance)
        reads = reads_for(far, self.pace(), DODGE_READS, DODGE_MIN_READS)
        note = {"run second": round(second, 1), "place": v["place"], "speed": round(m["speed"], 1),
                "away": round(flat(u, m["at"]), 1), "seconds": round(when, 1), "aside": round(aside, 2),
                "peace": m["peace"], "after": None}
        self.dodged += 1
        if len(self.dodges) < DODGES_KEPT:
            self.dodges.append(note)
        self.walk_by(view, pad, now, second, r, angle_change(angles(r["direction"])[1], side), reads,
                     "the level: aside, %d reads, from a vehicle %.1f away that comes at %.1f a second (%.1f s, %.1f to the "
                     "side)" % (reads, note["away"], m["speed"], when, abs(aside)), off_way=True, quick=True, dodge=note)
        return True
