"""port/winplay/driver_rules/last_fight.py: the last level's end, from the hall after the flight to its last opponent.

The hall's far door stays shut until its guards are beaten, so they are waited for and fought. Under the hall's walkway are
spaces that the planner does not know as such; the unit climbs out of them. From the ledge behind the door it jumps onto a
round floor, on which the last opponent stands. That one can be hurt only in short windows, which the level's scripts count
down in one global number; between them it strikes the unit down in one or two blows, and the unit keeps away along the outer
ring of the floor. The places are the level's own."""

import math

from winplay.driver_rules import flight, goal_now, insert_goals

LEVEL = flight.LEVEL
# the hall's guards, two squads, come once the unit is some way in, its far door opens once they are beaten, and they do not come
# after a unit that has got past them: so in, and to them, until none has been left for BEATEN ticks
DOOR, GUARDS, SQUADS, BEATEN = 12055, "guards15", (91, 92), 240
GUARDS_STEPS = (("stand", (1.6, 171.0, 23.6), ("runs", 347), ("inside", 55)), ("wait", ("inside", 55), ("structure", 3)))
# under the hall's walkway and its ramp are spaces 1.0 high, open at a few places only: a fight can push the unit in, and the planner
# knows no ceilings. Each: the box of it (x, y, and its height at the most), the places to the opening, and where to jump up to
CRAWLS = (((-6.5, -2.5, 171.5, 177.7, 23.45), ((-4.4, 174.5), (-4.85, 175.4), (-4.85, 176.2)), (-3.3, 176.2)),
          ((-6.5, -2.5, 177.7, 181.0, 23.45), ((-4.95, 179.0), (-4.85, 177.5), (-4.85, 176.4)), (-3.3, 176.4)),
          ((0.4, 7.0, 162.0, 170.0, 22.1), ((3.4, 164.6), (3.05, 166.1)), (3.75, 164.9)))
# the goal of the last fight: down onto the round floor, 3.6 off the ledge and 1.5 lower, and there until global 20 is set
HALL = "last15"
HALL_STEPS = (("wait", ("below", 21.6, (-29.0, 198.0), 11.3)), ("stand", (-26.0, 197.0, 21.0), ("global", 20)))
# the jump: where the run-up begins, the x at which the unit jumps, what it goes for; so much sooner or later at each try after
# one that fell short; and a run's pace, a tick from its sixth on (the ledge ends at x -14.5)
START, EDGE, TO, SOONER, PACE = (-11.4, 196.9, 22.7), -14.25, (-20.5, 197.0, 21.0), (0.0, 0.1, -0.08, 0.2), 0.0755
SAVED = -4.5                    # the save's ledge begins here; a fight's steps to the side lead off it
# the last opponent's squad, and the level's globals: the window's count, set once the window's harm is enough, set at the end
CHIEF, WINDOW, ENOUGH, OVER = 102, "g3", "g15", "g20"
MIDDLE, RING, INNER = (-29.0, 198.0), 10.1, 8.3     # the round floor's middle, how far out the unit walks, and where the ring begins
# degrees round the floor at which the ring is open to its inner part, and for how many to either side; a wall as high as
# the unit's eyes stands between them, from and to so far out; and what else stops a shot: the pillars inside and the blocks
# on the ring, so many degrees past an opening, from and to so far out, and half as wide as that
OPENINGS, OPEN, WALL, PILLARS, BLOCKS = (31.0, 121.0, 211.0, 301.0), 11.0, (7.7, 8.7), (14.0, 3.6, 7.6, 1.1), (9.0, 9.0, 10.5, 0.6)
JUMPED = (3.0, 13.0)            # so many degrees before a block's middle the unit jumps, for it is 0.7 high
STILL = 300                     # ticks the last opponent stands in one place before the unit draws it out
SHOT = 14.0                     # it is fired at from so far in a window;
TOUCH, SOON = 4.5, 32           # nearer than this the unit walks on in a window too; the script that runs just before a window
CLOSE, TURN = 9.0, 25.0         # nearer than this it walks on, by so many degrees round the floor at a time


# ---- the round floor

def turn(degrees):
    """An angle between -180 and 180."""
    return (degrees + 180.0) % 360.0 - 180.0


def angle_of(place):
    """Where on the round floor a place is, in degrees round its middle."""
    return math.degrees(math.atan2(place[1] - MIDDLE[1], place[0] - MIDDLE[0]))


def out_of(place):
    """How far from the round floor's middle a place is."""
    return math.dist(place[:2], MIDDLE)


def ring_place(angle, out=RING):
    """The place of the outer ring at angle (degrees)."""
    a = math.radians(angle)
    return (MIDDLE[0] + out * math.cos(a), MIDDLE[1] + out * math.sin(a), 21.0)


def round_to(pos, foe, away=True, way=0.0):
    """The next place of the ring for a unit at pos, away from foe or toward it, the way round (1 or -1), and whether to
    jump. One that goes away keeps the way it went, but where the foe stands ahead: with the foe on its own radius it would
    turn at every look and stay where it is."""
    mine = angle_of(pos)
    off = turn(angle_of(foe) - mine)
    side = 1.0 if off >= 0.0 else -1.0
    if away:
        side = way if way and not 12.0 < off * way < 150.0 else -side
    for a in OPENINGS:
        block = a + BLOCKS[0]
        ahead = turn((block - mine) * side)     # (degrees to the block on that way)
        if JUMPED[0] < ahead < JUMPED[1]:
            return ring_place(block + side * JUMPED[1]), side, True
        if ahead >= JUMPED[1] and ahead - TURN < JUMPED[1]:
            return ring_place(block - side * (JUMPED[1] - 1.5)), side, False
    # (at the wall's foot it is out from it first: the unit gets nowhere along it)
    return ring_place(mine + side * (TURN if out_of(pos) > WALL[1] + 0.4 else 5.0)), side, False


def clear(pos, foe):
    """Whether a shot from pos reaches foe: over no wall between the ring and the inner floor, and past the pillars."""
    n = max(1, int(math.dist(pos[:2], foe[:2]) / 0.2))
    for k in range(n + 1):
        x, y = (p + (q - p) * k / n - m for p, q, m in zip(pos, foe, MIDDLE))
        at = math.degrees(math.atan2(y, x))
        if WALL[0] < math.hypot(x, y) < WALL[1] and min(abs(turn(at - a)) for a in OPENINGS) > OPEN:
            return False
        for past, first, last, half in (PILLARS, BLOCKS):
            for a in OPENINGS:
                c, s = math.cos(math.radians(a + past)), math.sin(math.radians(a + past))
                if first < x * c + y * s < last and abs(y * c - x * s) < half:
                    return False
    return True


def post(pos, foe):
    """Where to wait for a window: the nearest opening of the ring that is not near foe."""
    posts = [ring_place(a) for a in OPENINGS]
    good = [p for p in posts if math.dist(p[:2], foe[:2]) >= CLOSE] or posts
    return min(good, key=lambda p: math.dist(p[:2], pos[:2]))


# ---- where the fight is

def on_floor(driver, pos):
    """Whether the unit is on the round floor in the level's last fight, or over it in a jump."""
    return driver.s.get("later") == LEVEL and goal_now(driver) == HALL and pos is not None and pos[2] < 24.0 and out_of(pos) < 11.8


def on_ledge(driver, pos):
    """Whether the unit stands where the save before the last fight sets it down: on a ledge, within reach of the guards."""
    return driver.s.get("later") == LEVEL and goal_now(driver) == DOOR and pos is not None and pos[0] < SAVED


def window(s):
    """Whether the last opponent can be hurt now."""
    now = s.get("ex") or {}
    return bool(now.get(WINDOW)) and not now.get(ENOUGH)


def beaten(s, tick):
    """Whether the hall's guards have come and none of them has been left for BEATEN ticks."""
    if (s.get("later_step", {}).get(GUARDS) or (0,))[0] < 1:
        s.pop("guards", None)                   # (they have yet to come)
        return False
    if any(a[1] in SQUADS for a in s.get("actors") or ()) or not 0 <= tick - s.get("guards", -1 << 30) < 1 << 20:
        s["guards"] = tick
    return tick - s["guards"] >= BEATEN


class LastFight:
    """The hall's guards, the ways out from under its walkway, the jump, and the fight on the round floor."""

    USES = ("fight", "fight_end", "flat", "hidden", "later_go", "later_ground", "later_stop", "later_walk", "log", "look_at", "passed",
            "push", "restored", "send", "shield", "where")
    NEEDS = ("later",)

    @classmethod
    def begin(cls, names):
        """The guards' goal and the last fight's steps put into the driver's list, where the flight is in it."""
        later = names["later"]
        level = getattr(later, "LEVELS", {}).get(LEVEL)
        if not level or flight.GOAL not in level["goals"]:
            return False
        goals = level["goals"]
        if DOOR in goals and GUARDS not in goals:
            i = goals.index(DOOR)
            level["waits"][GUARDS] = GUARDS_STEPS
            insert_goals(later, LEVEL, goals[:i] + (GUARDS,) + goals[i:])
        if len(level["waits"].get(HALL, ())) == 1:
            level["waits"][HALL] = HALL_STEPS
        return True

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        s = self.s
        if goal in (GUARDS, DOOR) and self.climb(tick, pos, fw):
            return
        if goal == GUARDS and beaten(s, tick):
            s.pop("guards")
            self.later_stop()
            self.passed(seconds, tick, pos, "none of the hall's guards is left")
        elif goal == HALL and pos[2] > 22.0 and pos[0] > EDGE - 0.5:
            s.setdefault("later_step", {}).pop(HALL, None)
            if s.get("leaping", 0) <= tick:
                s.pop("pending", None)
            self.leap_at(seconds, tick, reads, pos, fw)
        elif not (goal == HALL and on_floor(self, pos) and (
                0 < s.get("leaping", 0) - tick < 200 or self.keep_away(seconds, tick, reads, pos, fw))):
            super().later_walk(seconds, tick, reads, pos, fw, goal)

    def later_ground(self, tick, reads, pos):
        # (the driver's look at the floor round the unit; here it serves to write a jump's way down)
        path, until = self.s.get("leap_path"), self.s.get("leaping", 0)
        if path is not None and pos is not None and path[-1][0] < tick <= until:
            path.append((tick, pos))
        elif path is not None and (tick > until or tick < path[0][0]):
            self.log("the jump's way: %s" % "; ".join("t%d %s" % (t, self.where(p)) for t, p in path))
            self.s.pop("leap_path")
        super().later_ground(tick, reads, pos)

    # ---- the hall

    def climb(self, tick, pos, fw):
        """Out of the space under the hall's walkway: to its opening place by place, and a jump up. False where the unit is
        not in it."""
        s = self.s
        if 0 < s.get("climb_until", 0) - tick < 200:
            return True                         # (the jump is let end)
        for (x0, x1, y0, y1, top), places, to in CRAWLS:
            if x0 <= pos[0] <= x1 and y0 <= pos[1] <= y1 and pos[2] < top:
                break
        else:
            s.pop("climbing", None)
            return False
        c = s.get("climbing")
        if not c or c[0] != places:
            c = s["climbing"] = [places, min(range(len(places)), key=lambda k: self.flat(pos, places[k]))]
            self.log("t%d under the walkway at %s: to its opening" % (tick, self.where(pos)))
        at = places[c[1]]
        if self.flat(pos, at) > 0.3:
            self.push(pos, fw, at + (pos[2],), max(4, min(12, int(self.flat(pos, at) / 0.046))), tick, "later", pace=0.7)
            s.pop("pending", None)
        elif c[1] + 1 < len(places):
            c[1] += 1
        else:
            self.push(pos, fw, to + (pos[2],), 36, tick, "later", jump="crouched")
            s["climb_until"] = tick + 55
        s["later_moves"] = True
        return True

    def leap_at(self, seconds, tick, reads, pos, fw):
        """From the ledge over to the round floor: to the run-up's place, the view on the far side, and the run with the jump
        at the edge, the legs drawn up in the air."""
        s = self.s
        if s.get("leaping", 0) > tick and s["leaping"] - tick < 200:
            return                              # (the last one is let end)
        if self.flat(pos, START) > 1.2:
            self.later_go(seconds, tick, reads, pos, fw, HALL, {"point": START, "near": 0.8})
            return
        if self.flat(pos, START) > 0.3:
            self.push(pos, fw, START, max(4, int(self.flat(pos, START) / 0.046)), tick, "later", pace=0.7)
            s.pop("pending", None)
            return
        if self.look_at(TO, pos, fw, tick, 6.0):
            return
        n = s["leaps"] = s.get("leaps", 0) + 1
        size, long = self.flat(pos, TO), math.hypot(fw[0], fw[1]) or 1.0
        dx, dy, fx, fy = (TO[0] - pos[0]) / size, (TO[1] - pos[1]) / size, fw[0] / long, fw[1] / long
        run = max(4, int((pos[0] - EDGE - SOONER[(n - 1) % len(SOONER)]) / (PACE * -dx)) + 5)
        self.log("%.1f s t%d: over the gap from %s, the jump after %d ticks (try %d)" % (seconds, tick, self.where(pos), run, n))
        self.send(["+0 drop", "+0 stick right 0 0", "+0 stick left %.3f %.3f" % (dx * fy - dy * fx, dx * fx + dy * fy),
                   "+%dt press a-button 4t" % run, "+10t press left-thumb 44t", "+56t stick left 0 0"])
        s["leaping"], s["leap_path"] = tick + run + 75, [(tick, pos)]
        # (the driver lets a jump end that stands here: a fight begun in the air would take the stick before the far edge)
        s["pending"] = {"t0": tick, "n": run + 70, "from": pos, "target": TO, "why": "later", "careful": True, "jump": True}

    # ---- on the round floor

    def keep_away(self, seconds, tick, reads, pos, fw):
        """Away from the last opponent, or toward it in its window. False where it is not there."""
        s = self.s
        foes = [a[3] for a in s.get("actors") or () if a[1] == CHIEF]
        if not foes or (s.get("ex") or {}).get(OVER):
            return False
        foe, is_open = min(foes, key=lambda p: math.dist(p, pos)), window(s)
        d = self.flat(foe, pos)
        self.tell_floor(seconds, tick, pos, foe, is_open)
        if out_of(pos) < INNER:                 # (back out by the opening it came in by)
            out = min(OPENINGS, key=lambda a: abs(turn(a - angle_of(pos))))
            self.later_go(seconds, tick, reads, pos, fw, ("ring", out), {"point": ring_place(out), "near": 0.8})
            return True
        if s.get("later_way"):
            self.later_stop()
            s.pop("later_way", None)
        soon = (s.get("later_threads") or {}).get(SOON) and not is_open
        if TOUCH + (1.0 if soon else 0.0) < d < CLOSE and (is_open or soon) and clear(pos, foe):
            to = None
        elif d < CLOSE and not is_open or d < TOUCH:
            to, s["round"], over = round_to(pos, foe, True, s.get("round", 0.0) if s.get("later_moves") else 0.0)
        else:
            to, over = self.wait_place(tick, pos, foe)
        if to is None:
            self.look_at(foe, pos, fw, tick, 6.0 if d < CLOSE and (is_open or soon) else 10.0)
            s["ring_at"] = None                 # (it stands because it looks, and is not held)
            return True
        self.walk_ring(tick, pos, fw, *self.past_crates(tick, pos, to, over))
        return True

    def tell_floor(self, seconds, tick, pos, foe, is_open):
        """The window's change, and where both are, to the log."""
        s, d = self.s, self.flat(foe, pos)
        if is_open != s.get("window"):
            s["window"] = is_open
            self.log("%.1f s t%d: the last opponent, %.1f away, can %s, at %s" % (
                seconds, tick, d, "be hurt" if is_open else "not be hurt: the unit keeps away", self.where(pos)))
        if not 0 <= tick - s.get("kept", -1000) < 60:
            s["kept"] = tick
            self.log("t%d on the round floor at %s, the last opponent %.1f away at %s" % (
                tick, self.where(pos), d, self.where(foe)))

    def wait_place(self, tick, pos, foe):
        """Far from it, or a wall between them: (the next place on the ring to an opening, whether to jump), or None in the
        first's place where the unit is there. An opponent that has stood still for a while waits as well: the unit goes
        nearer until it comes."""
        still = self.s.get("stood")
        if not still or still[0] > tick or math.dist(still[1], foe) > 1.0:
            still = self.s["stood"] = (tick, foe)
        to = foe if tick - still[0] > STILL else post(pos, foe)
        if self.flat(pos, to) < 0.6:
            return None, False
        step, _, over = round_to(pos, to, False)
        return step if over or self.flat(pos, to) > 5.0 else to, over      # (a block may stand between even when it is near)

    def past_crates(self, tick, pos, to, over):
        """The place to go to and whether to jump, for a unit that may be held: crates lie on the ring, which the level's
        mesh does not show. Two jumps over what holds it, and where that does nothing the other way round, past the opponent
        if need be."""
        s = self.s
        was = s.get("ring_at")
        if not was or not 0 <= tick - was[0] < 90 or self.flat(pos, was[1]) > 0.3:
            s["ring_at"] = (tick, pos, 0)
        elif tick - was[0] >= 18 and not over:
            s["ring_at"] = (tick, pos, was[2] + 1)
            self.log("t%d held at %s on the ring: %s" % (tick, self.where(pos), "a jump" if was[2] < 2 else "the other way round"))
            if was[2] < 2:
                over, to = True, round_to(pos, to, False)[0]
            else:
                s["ring_at"], s["turned"] = None, (tick + 90, -(s.get("round") or 1.0))
        if 0 < (s.get("turned") or (0, 0.0))[0] - tick <= 90:
            s["round"] = s["turned"][1]
            to, _, over = round_to(pos, ring_place(angle_of(pos) + s["round"] * 60.0), False)
        return to, over

    def walk_ring(self, tick, pos, fw, to, over):
        s = self.s
        self.send(["+0 drop"])                  # (what the last push still has to come, its stop above all)
        if over:
            self.push(pos, fw, to, 40, tick, "later", jump=True)
            s["leaping"] = tick + 42
        else:
            self.push(pos, fw, to, max(10, min(24, int(self.flat(pos, to) / 0.066))), tick, "later")
            s.pop("pending", None)
        s["later_moves"] = True

    # ---- the driver's own fight, held back or let loose

    def fight(self, seconds, tick, pos, fw, *more, **named):
        s, around = self.s, self.s.get("actors") or ()
        chiefs, floor = [a for a in around if a[1] == CHIEF], on_floor(self, pos)
        s["at_floor"] = pos if floor else None
        why = "nothing hurts it now" if floor and chiefs and not window(s) else \
            "no place for one" if on_ledge(self, pos) else \
            "it is too near" if floor and window(s) and min((self.flat(a[3], pos) for a in chiefs), default=0.0) < TOUCH else None
        if why:
            self.fight_end(tick, why)
            return False
        if not floor or not window(s):
            return super().fight(seconds, tick, pos, fw, *more, **named)
        # (fired at from as far as the floor is wide and without a rest; and no shot is held back for a friend in its line,
        # for they stand all round it)
        s.pop("spent", None)
        if s.get("fight"):
            s["fight"]["rest_until"] = 0
        usual, self.o, s["actors"] = self.o, dict(self.o, fight_range=SHOT, fight_near=SHOT), chiefs
        try:
            return super().fight(seconds, tick, pos, fw, *more, **named)
        finally:
            self.o, s["actors"] = usual, around

    def hidden(self, a, d, tick):
        if a[1] == CHIEF and self.s.get("at_floor") is not None and window(self.s):
            return not clear(self.s["at_floor"], a[3])  # (it looks at others mostly: its own sight says nothing of a wall)
        return super().hidden(a, d, tick)

    def shield(self, seconds, tick, pos, fw):
        if on_floor(self, pos) or on_ledge(self, pos):
            self.s.pop("retreat", None)
            return False
        return super().shield(seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        if on_ledge(self, pos):
            self.s.pop("restored", None)
        return super().restored(seconds, tick, pos)
