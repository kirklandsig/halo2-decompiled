"""Move the unit to cover when its shield is low and guide it forward again.

Start at shield for the decision to retreat and the walk back. shelter moves the unit to cover
during a planned wait. returning follows the way forward after a retreat or a trip to a weapon.
It also guides the unit back to a vehicle."""
import math

from driver import levels, walk
from driver.geometry import flat
from driver.levels import level3
from driver.look import LET_GO

SHIELD_LOW = 0.45           # under this the unit goes back, where the goal says no other
BACK, FAR_BACK = 4.0, 9.0   # how far back to look first, and on the later levels
MAX_TRAIL_RISE = 1.0        # a higher trail point may be on a ledge the unit fell from
TRAIL = 120                 # so many of the places the unit walked are kept
OFF_TRAIL = 1.5             # so far above or below the newest of them, and steeper than a stair, it was lifted or fell
FALL = 6                    # a fall is measured against each of so many newest places, for some were noted in the air
# ticks a retreat may last, and ticks to suppress the usual shield retreat after no_use sets run_on
RETREAT_FOR, RUN_ON_FOR = 900, 500
PINNED, GROUND = 60, 1.0    # a walk back that gets no farther than GROUND in so many ticks is blocked,
PAUSE = 90                  # counted anew after a fight of more ticks than this
HURTS = 0.15                # the loss of body and shield at a retreat's end that sends the unit farther back
RETURN_STATE = ("return", "return_last", "return_stuck", "return_from")


def nearest_enemy_distance(place, foes):
    """Return the distance to the nearest enemy, with all positions in the same coordinate frame."""
    return min(math.dist(q, place) for q in foes)


class Retreat:
    """The way back and the way forward again. s["retreat"] is the tick a retreat began at, s["retreat_path"] the places
    still to walk back by, and s["return"] those to come forward by after it."""

    # ---- where to

    def cover(self, pos):
        """Return a route in world coordinates to the nearest reachable cover in the goal's COVER list.
        Consider routes whose starting area contains the unit, so it can walk straight to the first point.
        Reject routes that pass too close to enemies or end too close to them. Return None if none remain."""
        s = self.s
        known = levels.COVER.get(self.goal, ()) if "goal" in s and "origin" in s else ()
        at = self.frame(pos) if known else None
        got = [way for way, (x0, x1, y0, y1, *z) in known if x0 <= at[0] <= x1 and y0 <= at[1] <= y1 and
               (z[0] <= at[2] <= z[1] if z else abs(at[2] - way[0][2]) <= 0.5)]
        foes = [self.frame(a.place) for a in self.foes(pos, 12.0)] if got else ()
        if foes:
            here = nearest_enemy_distance(at, foes)
            got = [w for w in got if nearest_enemy_distance(w[-1], foes) >= min(4.0, here + 0.5) and
                   min(nearest_enemy_distance(p, foes) for p in w) >= min(4.0, here) - 1.0]
        if not got:
            return None
        way = [self.world(q) for q in min(got, key=lambda w: flat(at, w[-1]))]
        # (from beside the last place straight to it, not first back out into the open; a way of three places or
        # more goes round something)
        return way[-1:] if len(way) == 2 and flat(pos, way[-1]) < flat(way[0], way[-1]) else way

    def shelter(self, goal, tick, pos, fw):
        """Walk to the goal's SHELTER during a wait. Return True while the walk is under way.
        Crouch there if the goal is in CROUCHED.
        Try again if a fight moves the unit away. Stop after twelve pushes in one attempt.
        An attempt more than 700 ticks old starts over."""
        s, way = self.s, levels.SHELTER.get(goal)
        if not way or "origin" not in s:
            return False
        at, c = self.frame(pos), s.get("shelter")
        if c is None or c["goal"] != goal or not 0 <= tick - c["tick"] <= 700:
            c = s["shelter"] = {"goal": goal, "tick": tick, "i": 0 if flat(at, way[-1]) > 1.0 else len(way) - 1, "n": 0}
        while c["i"] < len(way) and flat(at, way[c["i"]]) <= 0.35:
            c["i"] += 1
        if c["i"] >= len(way) or c["n"] >= 12:
            if flat(at, way[-1]) <= 0.8:
                if goal in levels.CROUCHED:
                    self.crouch(tick)
            elif c["i"] >= len(way):
                s.pop("shelter")            # (a fight since)
            return False
        if self.pending_push(tick):
            return True
        c["n"], to = c["n"] + 1, way[c["i"]]
        s.pop("pending", None)
        if c["n"] == 1:
            self.log("t%d to the cover at (%.1f, %.1f) for the wait before volume %s, from %s" % (
                tick, *way[-1][:2], goal, self.where(pos)))
        self.push(pos, fw, self.world(to), walk.push_ticks(flat(at, to), least=4, most=40), tick, "away")
        return True

    def crouch(self, tick):
        """Crouch, and stay so for as long as every tick with a sample asks for it again (stand_up)."""
        if "crouched_at" not in self.s:
            self.send(["+0 down left-thumb"])
        self.s["crouched_at"] = tick

    def stand_up(self, tick):
        """End the crouch if nothing asked for it at this TICK. Goals.play calls it after the choice of what to do."""
        if self.s.get("crouched_at", tick) != tick:
            self.s.pop("crouched_at")
            self.send(["+0 up left-thumb"])

    # ---- back

    def shield(self, seconds, tick, pos, fw):
        """Start or continue a retreat when the shield is low. Return True while the retreat controls the unit.
        The unit normally waits for the shield to reach 0.95. The retreat can also end after RETREAT_FOR
        ticks or when the unit keeps taking hits in cover."""
        s, vitality = self.s, self.s.get("vitality")
        if not vitality:
            return False
        self.record_trail(pos, vitality.shield)
        if s.get("retreat"):
            return self.on_retreat(seconds, tick, pos, fw, vitality)
        return vitality.shield < self.turn_back_at(tick) and bool(s["trail"]) and \
                self.begin_retreat(seconds, tick, pos, fw, vitality)

    def record_trail(self, pos, shield):
        """Add the unit's place to s["trail"] once it is 0.5 from the newest one, seen from above, so that the way back
        goes round what the walk went round. s["trail_healed"] tells for each place whether the shield was full there.
        A lift or a fall clears both: there is no way back from there. During a retreat nothing is added."""
        s = self.s
        trail, full = s.setdefault("trail", []), s.setdefault("trail_healed", [])
        if s.get("retreat"):
            return
        if trail and abs(pos[2] - trail[-1][2]) > max(OFF_TRAIL, flat(pos, trail[-1])) or \
                any(p[2] - pos[2] > max(OFF_TRAIL, flat(pos, p)) for p in trail[-FALL:]):
            trail.clear()
            full.clear()
        if not trail or flat(pos, trail[-1]) >= 0.5:
            trail.append(pos)
            full.append(shield >= 0.99)
            del trail[:-TRAIL], full[:-TRAIL]
        elif shield >= 0.99:
            full[-1] = True

    def turn_back_at(self, tick):
        """The shield under which the unit turns back at this goal; 0 where back is worse than on."""
        s, goal = self.s, self.goal
        if 0 <= tick - s.get("run_on", tick + 1) <= RUN_ON_FOR or goal in levels.NO_BACK or \
                s.get("on_deck") is not None:
            return 0.0
        return levels.DASH[goal][1] if goal in levels.DASH else SHIELD_LOW

    def begin_retreat(self, seconds, tick, pos, fw, vitality):
        """Start a retreat to known cover or back along the unit's trail and try the first step.
        Return True when the retreat starts. Return False if staying put is at least as good."""
        s, cover = self.s, self.cover(pos)
        trail, i = s["trail"], self.back_to(pos, bool(cover))
        if i is None or flat(pos, cover[-1] if cover else trail[i]) <= 0.5:
            return False
        goal, turned = self.goal, s.setdefault("turned_back", {})
        turned[goal] = turned.get(goal, 0) + 1
        way = trail[i:self.joins(i, pos) + 1]
        for k in ("retreat_last", "retreat_stood", "retreat_from", "retreat_most", "retreat_ground", "pending", "climb",
                  *RETURN_STATE):
            s.pop(k, None)
        s.update(retreat=tick, retreat_i=i, retreat_cover=bool(cover),
                 retreat_path=list(cover) if cover else [p for p in way[::-1] if flat(p, pos) > 0.5 or p is trail[i]],
                 retreat_back=(cover[::-1] if cover else list(way)) + [pos])
        search = s.get("search")
        if search:                          # (a cell the unit was driven out of costs more)
            here = self.cell_of(search, pos), self.floor_of(search, pos)
            search["fails"][here] = search["fails"].get(here, 0) + 2
        self.send(LET_GO)
        to = cover[-1] if cover else trail[i]
        self.log("%.1f s t%d: shield %.2f at %s: %s %s, %.2f away, by %d places" % (
            seconds, tick, vitality.shield, self.where(pos), "out of sight at" if cover else "back along the trail to",
            self.where(to), flat(pos, to), len(s["retreat_path"])))
        self.retreat_step(tick, pos, fw)
        return True

    def back_to(self, pos, cover):
        """Return the index of a point on the trail to retreat to.
        Look at least BACK units away. On later levels, whose halls are wide, try FAR_BACK first.
        Prefer points where the shield was full. Among those, favor points farther from the nearest enemy
        and paths that bring the unit little closer to any enemy. Take the latest qualifying point.
        If there are full-shield points but none passes the path test, return None unless the unit has
        a separate route to cover. If no point far enough away had a full shield, take the latest point
        far enough away, or the first point on the trail if none is far enough."""
        s = self.s
        trail, full = s["trail"], s["trail_healed"]
        far = [i for i, p in enumerate(trail) if flat(pos, p) >= (FAR_BACK if s.get("later") else BACK)] or [
            i for i, p in enumerate(trail) if flat(pos, p) >= BACK]
        safe = [i for i in far if full[i]]
        foes = [a.place for a in self.foes(pos, 12.0)]
        if foes:
            here = nearest_enemy_distance(pos, foes)
            away = [i for i in safe if nearest_enemy_distance(trail[i], foes) >= here + 1.0]
            past = [i for i in away or safe if
                    min(nearest_enemy_distance(p, foes) for p in trail[i:self.joins(i, pos) + 1]) >= here - 0.6]
            if safe and not past and not cover:
                return None
            safe = past or away or safe
        return safe[-1] if safe else far[-1] if far else 0

    def joins(self, i, pos):
        """Where the way back to the trail's place i begins: the first place from i on within 1.2 of the unit (so without
        the loops the trail makes since), or its end."""
        trail = self.s["trail"]
        return next((k for k in range(i, len(trail)) if math.dist(trail[k], pos) <= 1.2), len(trail) - 1)

    def on_retreat(self, seconds, tick, pos, fw, vitality):
        """Continue the retreat or wait at the end of its path. Return True while the retreat continues.
        Return False when the unit can go forward again or gives up the wait. If the unit still takes hits
        while it waits, in_danger in goals.py may start a fight from there."""
        s = self.s
        if self.pending_push(tick):
            return True
        s.pop("pending", None)
        if vitality.shield >= 0.95 or tick - s["retreat"] > RETREAT_FOR:
            back = s.pop("retreat_back", None) or []
            if back:
                k = min(range(len(back)), key=lambda i: flat(pos, back[i]))
                # (not to where the unit had slipped off a floor's edge as it turned back, or stood right at it)
                s["return"], s["return_from"] = [p for p in back[k + 1:] if self.has_floor(p)], tick
            self.log("t%d shield %.2f at %s: forward again by %d places of the trail" % (
                tick, vitality.shield, self.where(pos), len(s.get("return") or ())))
            s.pop("retreat", None)
            s.pop("retreat_stood", None)
            return False
        if self.retreat_step(tick, pos, fw) or self.farther_back(seconds, tick, pos, fw, vitality):
            return True
        if self.no_use(seconds, tick, pos, vitality):
            return False
        if "retreat_from" not in s:
            s["retreat_from"], s["stood_body"] = tick, vitality.body
        s["retreat_stood"] = tick
        return True

    def farther_back(self, seconds, tick, pos, fw, vitality):
        """Extend the retreat to an earlier point where the shield was full if the unit keeps taking damage.
        Return True when the retreat extends. Stay in known cover because the trail leads out of it."""
        s, left = self.s, vitality.body + vitality.shield
        most = s["retreat_most"] = max(left, s.get("retreat_most", 0.0))
        if left >= most - HURTS or s.get("retreat_cover"):
            return False
        s["retreat_most"] = left
        trail, full, i = s["trail"], s["trail_healed"], s.get("retreat_i", 0)
        older = [k for k in range(i) if flat(trail[k], trail[i]) >= 1.0 and full[k]] if i < len(trail) else ()
        if not older:
            return False
        s["retreat_i"], s["retreat_path"] = older[-1], trail[older[-1]:i][::-1]
        self.send(LET_GO)                   # (of a fight from there)
        self.log("%.1f s t%d: still hit at %s, body %.2f, shield %.2f: further back to %s by %d places" % (
            seconds, tick, self.where(pos), vitality.body, vitality.shield, self.where(trail[older[-1]]), len(s["retreat_path"])))
        self.retreat_step(tick, pos, fw)
        return True

    def no_use(self, seconds, tick, pos, vitality):
        """End the retreat and return True if waiting in cover no longer helps.
        The unit must have waited at least 60 ticks, taken a hit in the last 60 ticks and have no enemy
        within step_away. Give up the wait at an UNDYING goal when no fight is active. Otherwise, give up
        if the unit has lost at least 0.15 of its body strength since the wait began and has done no damage
        in the last 60 ticks. Run toward the goal if it is a volume. At a fight or a wait there is nowhere
        to run, so the unit can fight on from here."""
        s = self.s
        if tick - s.get("retreat_from", tick) < 60 or tick - s.get("hit_at", -10000) > 60 or \
                self.foes(pos, self.o["step_away"]):
            return False
        falls = vitality.body <= s.get("stood_body", 0.0) - 0.15 and \
                tick - (s.get("fight") or {}).get("harm_at", -10000) > 60
        no_way = falls and not isinstance(self.goal, int)
        if no_way or self.goal in level3.UNDYING and not (s.get("fight") or {}).get("on"):
            self.log("%.1f s t%d: shield %.2f, still hit at %s%s" % (
                seconds, tick, vitality.shield, self.where(pos),
                ", and nowhere to run to: the fight goes on" if no_way else " by those that cannot die: on"))
            for k in ("retreat", "retreat_stood", "retreat_from", "retreat_back", "retreat_path", "return",
                      "known_point", "known_line"):
                s.pop(k, None)
            s["run_on"] = tick
            return True
        if falls:
            self.run_for(seconds, tick, pos, "body %.2f, still falling at the retreat's end" % vitality.body, 400,
                         until_healed=True)
            return True
        return False

    @staticmethod
    def skip_place(path, pos):
        """A place not reached is taken off the path; where it is up a stair or a walk that the unit has come off, so
        are the path's others up there."""
        if path.pop(0)[2] - pos[2] > 0.3:
            path[:] = [q for q in path if q[2] - pos[2] <= 0.3]

    def advance_path(self, path, pos, last, stuck, max_rise=MAX_TRAIL_RISE):
        """Advance past nearby points and those above max_rise, skipping a blocked point after two short pushes.
        Return the count of consecutive pushes that barely moved the unit and the blocked point, if any."""
        stuck = stuck + 1 if last is not None and flat(pos, last) < 0.2 else 0
        skipped = None
        if path and stuck >= 2:
            skipped = path[0]
            self.skip_place(path, pos)
            stuck = 0
        while path and (flat(pos, path[0]) < 0.45 or path[0][2] - pos[2] > max_rise):
            path.pop(0)
        return stuck, skipped

    def blocked(self, tick, pos):
        """Whether the walk back has gained no ground for PINNED ticks: somebody or something stands in its way."""
        since, place, last = self.s.get("retreat_ground") or (tick, pos, tick)
        if not 0 <= tick - last <= PAUSE or flat(place, pos) >= GROUND:
            since, place = tick, pos
        self.s["retreat_ground"] = since, place, tick
        return tick - since >= PINNED

    def push_along_trail(self, tick, pos, fw, target):
        """Push toward the next point, allowing three extra ticks on the trail instead of the usual two."""
        ticks = walk.push_ticks(flat(pos, target), least=4, extra=3)
        self.push(pos, fw, target, ticks, tick, "away")

    def retreat_step(self, tick, pos, fw):
        """Push toward cover and return True while points remain. A known route to cover may climb a ramp.
        A blocked walk ends where the unit stands, so that it can fight from there."""
        s = self.s
        path = s.get("retreat_path") or []
        max_rise = math.inf if s.get("retreat_cover") else MAX_TRAIL_RISE
        s["retreat_stuck"], skipped = self.advance_path(
            path, pos, s.get("retreat_last"), s.get("retreat_stuck", 0), max_rise)
        s["retreat_last"] = pos
        if skipped is not None:
            self.log("t%d the retreat's place %s not reached from %s: skipped" % (
                tick, self.where(skipped), self.where(pos)))
        if path and self.blocked(tick, pos):
            self.log("t%d the way back is blocked at %s: no farther" % (tick, self.where(pos)))
            path.clear()
        if not path:
            s.pop("retreat_last", None)
            return False
        self.push_along_trail(tick, pos, fw, path[0])
        return True

    # ---- forward again

    def returning(self, tick, pos, fw):
        """Walk along s["return"]: forward again after a retreat, back from a trip to a weapon, or back for a vehicle.
        Return True while places are left. After that the walk goes on from the nearest known place.
        Skip a place after two pushes that hardly move the unit. Give up more than 900 ticks after s["return_from"].
        Boarding.fetch sets that tick 900 ahead for a vehicle, which makes 1800."""
        s, path = self.s, self.s.get("return")
        if path is None:
            return False
        if self.pending_push(tick):
            return True
        s.pop("pending", None)
        s["return_stuck"], _ = self.advance_path(path, pos, s.get("return_last"), s.get("return_stuck", 0))
        s["return_last"] = pos
        # (a fight on the way can have led the unit off it, to where a pit lies before the next place)
        if not path or tick - s.get("return_from", tick) > 900 or s.get("later") and self.fall_between(pos, path[0]):
            for k in RETURN_STATE + ("known_point", "fetching"):
                s.pop(k, None)
            self.log("t%d forward again to %s: the walk goes on" % (tick, self.where(pos)))
            return False
        self.push_along_trail(tick, pos, fw, path[0])
        return True
