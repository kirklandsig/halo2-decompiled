"""Guide the unit out from under the hall's walkway and through the fight with the last opponent.

Start with LastFight.later_walk for movement. It calls climb to escape the walkway and keep_away to move
on the round floor. Start with fight for the decision to fire.

The driver waits for the guards and jumps from the ledge onto the round floor. The level's scripts count down
short windows when the opponent can take damage. Between windows it can kill the unit in one or two blows.
The unit keeps its distance on the outer ring and fires during the windows."""

import math

from winplay.driver_rules import Rule, goal_now
from winplay.geometry import flat

LEVEL = 81                      # the last level's count of trigger volumes
# the driver's goals here: the hall's guards, the door behind them and the ledge past it, and the last fight
GUARDS, DOOR, HALL = "hall15", 12055, "last15"
# A fight can push the unit under the walkway or ramp. The planner sees no ceiling there.
# Each escape route gives (x_min, x_max, y_min, y_max, z_max), waypoints to the opening and a jump target.
CRAWLS = (((-6.5, -2.5, 171.5, 177.7, 23.45), ((-4.4, 174.5), (-4.85, 175.4), (-4.85, 176.2)), (-3.3, 176.2)),
          ((-6.5, -2.5, 177.7, 181.0, 23.45), ((-4.95, 179.0), (-4.85, 177.5), (-4.85, 176.4)), (-3.3, 176.4)),
          ((0.4, 7.0, 162.0, 170.0, 22.1), ((3.4, 164.6), (3.05, 166.1)), (3.75, 164.9)))
SAVED = -4.5                    # the save's ledge lies where x is less than this; a fight's steps to the side lead off it
CHIEF = 102                     # the opponent's squad
# three numbers of the level's script: what is left of the window in which the opponent can be hurt, whether it has been hurt
# enough in this one, and whether the fight is over
WINDOW, ENOUGH, OVER = "g3", "g15", "g20"

# The round floor, seen from above; angles in degrees round its middle
MIDDLE = (-29.0, 198.0)
FLOOR_MAX_Z, FLOOR_RADIUS = 24.0, 11.8  # exclusive limits, including jumps above the floor
RING = 10.1                     # how far from the middle the unit walks, on the ring
INNER = 8.3                     # and where the ring begins: nearer the middle the unit is inside the wall
WALL_IN, WALL_OUT = 7.7, 8.7    # the inner and the outer side of the wall between the ring and the floor within
OPENINGS = (31.0, 121.0, 211.0, 301.0)      # the middles of the openings in that wall,
OPEN = 11.0                     # each so far to either side
# what stands there once for each opening: (degrees past the opening, inner side, outer side, half its width)
PILLARS = (14.0, 3.6, 7.6, 1.1)
BLOCK_PAST = 9.0
BLOCKS = (BLOCK_PAST, 9.0, 10.5, 0.6)
JUMP_LAST, JUMP_FIRST = 3.0, 13.0       # so many degrees before a block's middle the unit jumps, for it is 0.7 high

REVERSE_MIN_DEGREES, REVERSE_MAX_DEGREES = 12.0, 150.0  # reverse if the foe is this far ahead on the ring
WALKWAY_PER_TICK, RING_PER_TICK = 0.046, 0.066          # walking distances used to time a push
FLOOR_REPORT_TICKS = 60

# Jump deadlines too far ahead can belong to a previous life after a checkpoint reset.
JUMP_LIMIT = 200                # exclusive upper bound on ticks left in a jump
CLIMB_TICKS = 55                # jump out from under the walkway
LEAP_TICKS = 42                 # jump on the ring
CLIMB_PUSH_TICKS, LEAP_PUSH_TICKS = 36, 40  # push lengths requested at the start of each jump
STUCK_TICKS = 18                # wait this long without moving before trying a jump
RING_EXPIRES = 90               # discard a reading of the unit's position this many ticks old
RING_JUMPS = 2                  # failed jumps before reversing direction
REVERSE_TICKS = 90              # ticks to walk the other way

# The fight on it
SHOT = 14.0                     # the opponent is fired at from no farther off
CLOSE = 9.0                     # nearer than this the unit walks away from it,
TURN = 25.0                     # so many degrees round the floor at a time,
TOUCH = 4.5                     # and nearer than this in a window too
SOON = 32                       # the script that runs just before a window
STILL_RADIUS = 1.0              # moving farther than this restarts the wait
STILL = 300                     # ticks the opponent stands in one place before the unit draws it out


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
    """Return (next point on the ring, direction of travel, whether to jump). Direction is 1 or -1.
    The way leads away from FOE, or toward it when AWAY is False. FOE can then be any place.
    When moving away, keep the previous direction WAY unless the foe is ahead. This prevents repeated turns
    when the unit and foe are nearly on the same radius."""
    mine = angle_of(pos)
    off = turn(angle_of(foe) - mine)
    side = 1.0 if off >= 0.0 else -1.0
    if away:
        side = way if way and not REVERSE_MIN_DEGREES < off * way < REVERSE_MAX_DEGREES else -side
    for a in OPENINGS:
        block = a + BLOCK_PAST
        ahead = turn((block - mine) * side)     # (degrees to the block on that way)
        if JUMP_LAST < ahead < JUMP_FIRST:
            return ring_place(block + side * JUMP_FIRST), side, True
        if ahead >= JUMP_FIRST and ahead - TURN < JUMP_FIRST:
            return ring_place(block - side * (JUMP_FIRST - 1.5)), side, False
    # (at the wall's foot it is out from it first: the unit gets nowhere along it)
    return ring_place(mine + side * (TURN if out_of(pos) > WALL_OUT + 0.4 else 5.0)), side, False


def clear(pos, foe):
    """Whether the line from pos to foe clears the wall, pillars and blocks on the ring."""
    n = max(1, int(math.dist(pos[:2], foe[:2]) / 0.2))
    for k in range(n + 1):
        x, y = (p + (q - p) * k / n - m for p, q, m in zip(pos, foe, MIDDLE))
        at = math.degrees(math.atan2(y, x))
        if WALL_IN < math.hypot(x, y) < WALL_OUT and min(abs(turn(at - a)) for a in OPENINGS) > OPEN:
            return False
        for past, first, last, half in (PILLARS, BLOCKS):
            for a in OPENINGS:
                c, s = math.cos(math.radians(a + past)), math.sin(math.radians(a + past))
                if first < x * c + y * s < last and abs(y * c - x * s) < half:
                    return False
    return True


def post(pos, foe):
    """Choose a waiting point among the openings. Exclude those near the foe if possible.
    Prefer a clear shot within range, then the shortest walk from pos."""
    posts = [ring_place(a) for a in OPENINGS]
    far = [p for p in posts if math.dist(p[:2], foe[:2]) >= CLOSE] or posts
    good = [p for p in far if math.dist(p[:2], foe[:2]) <= SHOT and clear(p, foe)]
    return min(good or far, key=lambda p: math.dist(p[:2], pos[:2]))


# ---- where the fight is

def on_floor(driver, pos):
    """Whether the unit is on the round floor in the level's last fight, or over it in a jump."""
    return driver.s.get("later") == LEVEL and goal_now(driver) == HALL and pos is not None and \
        pos[2] < FLOOR_MAX_Z and out_of(pos) < FLOOR_RADIUS


def on_ledge(driver, pos):
    """Whether the unit stands where the save before the last fight sets it down: on a ledge, within reach of the guards."""
    return driver.s.get("later") == LEVEL and goal_now(driver) == DOOR and pos is not None and pos[0] < SAVED


def window(s):
    """Whether the last opponent can be hurt now."""
    now = s.get("told") or {}
    return bool(now.get(WINDOW)) and not now.get(ENOUGH)


class LastFight(Rule):
    """The ways out from under the hall's walkway, and the fight on the round floor."""

    USES = ("fight", "fight_end", "hidden", "later_go", "later_stop", "later_walk", "log", "look_at", "push", "reset_walk",
            "restored", "send", "shield", "where")
    NEEDS = ("levels.later.LEVELS",)

    @classmethod
    def begin(cls, parts):
        return {GUARDS, DOOR, HALL} <= set(parts.levels.later.LEVELS.get(LEVEL, {}).get("goals", ()))

    def reset_walk(self):
        """Restart the wait for the opponent when the driver starts a new walk."""
        self.s.pop("chief_still_since", None)
        return super().reset_walk()

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        if goal in (GUARDS, DOOR) and self.climb(tick, pos, fw):
            return
        if goal == HALL and on_floor(self, pos) and (
                0 < self.s.get("leap_until", 0) - tick < JUMP_LIMIT or self.keep_away(seconds, tick, reads, pos, fw)):
            return
        super().later_walk(seconds, tick, reads, pos, fw, goal)

    # ---- the hall

    def climb(self, tick, pos, fw):
        """Out of the space under the hall's walkway: to its opening place by place, and a jump up. False outside it
        once the jump is over."""
        s = self.s
        if 0 < s.get("climb_until", 0) - tick < JUMP_LIMIT:
            return True                         # (the jump goes on to its end)
        for (x0, x1, y0, y1, top), places, to in CRAWLS:
            if x0 <= pos[0] <= x1 and y0 <= pos[1] <= y1 and pos[2] < top:
                break
        else:
            s.pop("climbing", None)
            return False
        c = s.get("climbing")
        if not c or c["places"] != places:
            c = s["climbing"] = {"places": places, "at": min(range(len(places)), key=lambda k: flat(pos, places[k]))}
            self.log("t%d under the walkway at %s: to its opening" % (tick, self.where(pos)))
        at = places[c["at"]]
        away = flat(pos, at)
        if away > 0.3:
            self.push(pos, fw, at + (pos[2],), max(4, min(12, int(away / WALKWAY_PER_TICK))), tick, "later", pace=0.7)
            s.pop("pending", None)
        elif c["at"] + 1 < len(places):
            c["at"] += 1
        else:
            self.push(pos, fw, to + (pos[2],), CLIMB_PUSH_TICKS, tick, "later", jump="crouched")
            s["climb_until"] = tick + CLIMB_TICKS
        s["later_moves"] = True
        return True

    # ---- on the round floor

    def keep_away(self, seconds, tick, reads, pos, fw):
        """Choose whether to move along the ring, wait or face the opponent for a shot.
        Return False to resume the usual walk when the opponent is absent or the fight is over."""
        s = self.s
        foes = [a.place for a in s.get("actors") or () if a.squad == CHIEF]
        if not foes or (s.get("told") or {}).get(OVER):
            return False
        foe, is_open = min(foes, key=lambda p: math.dist(p, pos)), window(s)
        d = flat(foe, pos)
        self.tell_floor(seconds, tick, pos, foe, is_open)
        if out_of(pos) < INNER:                 # Return to the ring through the nearest opening by angle.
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
            way = s.get("way_round", 0.0) if s.get("later_moves") else 0.0
            to, s["way_round"], jump_needed = round_to(pos, foe, True, way)
        else:
            to, jump_needed = self.wait_place(tick, pos, foe)
        if to is None:
            self.look_at(foe, pos, fw, tick, 6.0 if d < CLOSE and (is_open or soon) else 10.0)
            s["ring_at"] = None                 # (it stands because it looks, and is not held)
            return True
        self.walk_ring(tick, pos, fw, *self.past_crates(tick, pos, to, jump_needed))
        return True

    def tell_floor(self, seconds, tick, pos, foe, is_open):
        """The window's change, and where both are, to the log."""
        s, d = self.s, flat(foe, pos)
        if is_open != s.get("window_open"):
            s["window_open"] = is_open
            self.log("%.1f s t%d: the last opponent, %.1f away, can %s, at %s" % (
                seconds, tick, d, "be hurt" if is_open else "not be hurt: the unit keeps away", self.where(pos)))
        if not 0 <= tick - s.get("floor_told_at", -1000) < FLOOR_REPORT_TICKS:
            s["floor_told_at"] = tick
            self.log("t%d on the round floor at %s, the last opponent %.1f away at %s" % (
                tick, self.where(pos), d, self.where(foe)))

    def wait_place(self, tick, pos, foe):
        """Chooses the next point on the ring toward an opening where the unit can wait, and whether to jump.
        If the opponent stays put for more than STILL ticks, the unit approaches it to draw it out.
        Returns (None, False) when the unit is close enough to its destination."""
        since, place = self.s.get("chief_still_since") or (tick, foe)
        if since > tick or math.dist(place, foe) > STILL_RADIUS:
            since, place = tick, foe
        self.s["chief_still_since"] = (since, place)
        to = foe if tick - since > STILL else post(pos, foe)
        away = flat(pos, to)
        if away < 0.6:
            return None, False
        step, _, jump_needed = round_to(pos, to, False)
        # Even a nearby destination may have a block in the way.
        return step if jump_needed or away > 5.0 else to, jump_needed

    def past_crates(self, tick, pos, to, jump_needed):
        """Return the next destination and whether to jump when crates may block the walk around the ring.
        The level's mesh omits the crates. If the unit stays in one place, try two jumps to get past the obstacle.
        If the unit still cannot move, reverse direction for REVERSE_TICKS ticks, even if that leads past the opponent."""
        s = self.s
        since, place, jumps = s.get("ring_at") or (None, None, 0)
        if since is None or not 0 <= tick - since < RING_EXPIRES or flat(pos, place) > 0.3:
            s["ring_at"] = (tick, pos, 0)
        elif tick - since >= STUCK_TICKS and not jump_needed:
            s["ring_at"] = (tick, pos, jumps + 1)
            jump_needed = jumps < RING_JUMPS
            self.log("t%d held at %s on the ring: %s" % (
                tick, self.where(pos), "a jump" if jump_needed else "the other way round"))
            if jump_needed:
                to, _, _ = round_to(pos, to, False)
            else:
                s["ring_at"], s["other_way"] = None, (tick + REVERSE_TICKS, -(s.get("way_round") or 1.0))
        until, way = s.get("other_way") or (0, 0.0)
        if 0 < until - tick <= REVERSE_TICKS:
            s["way_round"] = way
            to, _, jump_needed = round_to(pos, ring_place(angle_of(pos) + way * 60.0), False)
        return to, jump_needed

    def walk_ring(self, tick, pos, fw, to, jump_needed):
        s = self.s
        self.send(["+0 drop"])                  # (what the last push still has to come, its stop above all)
        if jump_needed:
            self.push(pos, fw, to, LEAP_PUSH_TICKS, tick, "later", jump=True)
            s["leap_until"] = tick + LEAP_TICKS
        else:
            self.push(pos, fw, to, max(10, min(24, int(flat(pos, to) / RING_PER_TICK))), tick, "later")
            s.pop("pending", None)
        s["later_moves"] = True

    # ---- the driver's own fight, held back or let loose

    def fight(self, seconds, tick, pos, fw, *more, **named):
        s, around = self.s, self.s.get("actors") or ()
        chiefs, floor = [a for a in around if a.squad == CHIEF], on_floor(self, pos)
        s["at_floor"] = pos if floor else None
        why = None
        if floor and chiefs and not window(s):
            why = "nothing hurts it now"
        elif on_ledge(self, pos):
            why = "no place for one"
        elif floor and window(s) and (not chiefs or any(flat(a.place, pos) < TOUCH for a in chiefs)):
            why = "it is too near"          # (or it is not among those that the game shows)
        if why:
            self.fight_end(tick, why)
            return False
        if not floor or not window(s):
            return super().fight(seconds, tick, pos, fw, *more, **named)
        # Make the most of the short window. Skip the rest between fights, use SHOT as the range
        # and give the fight only the last opponent's squad so nearby friends do not hold up a shot.
        s.pop("left_alone", None)
        if s.get("fight"):
            s["fight"]["rest_until"] = 0
        usual, self.o, s["actors"] = self.o, dict(self.o, fight_range=SHOT, fight_near=SHOT), chiefs
        try:
            return super().fight(seconds, tick, pos, fw, *more, **named)
        finally:
            self.o, s["actors"] = usual, around

    def hidden(self, a, d, tick):
        if a.squad == CHIEF and self.s.get("at_floor") is not None and window(self.s):
            return not clear(self.s["at_floor"], a.place)  # (it looks at others mostly: its own sight says nothing of a wall)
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
