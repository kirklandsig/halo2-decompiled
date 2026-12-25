"""port/winplay/driver_rules/boarding.py: the fight that is won by boarding, and the stretches that are run.

The ninth level ends with an opponent that floats round the hall on a car of its own, and guards come without an end as long
as it is there. By the level's script the fight is won when a player sits on the car and the opponent has no strength left
but what it cannot lose; the script looks every 30 ticks, for 150 after it has seen the player there. Then the player is
thrown off, and a new opponent comes, whole again. So it is won in one ride or not at all. The car comes first here: as long
as it is low and near the unit goes to it, through its guards and with a falling shield, and strikes only at one at arm's
length; on the car it strikes as fast as the game takes it. While the car is away the driver fights as it does elsewhere.

On the way there, and at a few places of the eleventh to the fourteenth level, two more rules serve. Before the goals of
CLEAR the unit first beats everybody near it, for behind them more come without an end, or with each step. On the way to the
goals of PAST it runs, and fights only what holds it up."""

import math

from winplay.driver_rules import Rule, goal_now, stand_still, step_at

LEVEL = 112                     # the ninth level, by its count of trigger volumes
GOAL, STEP = "board9", "board"  # the driver's name for its last fight, and the word of its step
BEFORE, FOOT = 6080, "foot9"    # the ramp up to it has rails: a goal beside its foot, or the driver's way leads against their end
FOOT_AT = (-9.0, 128.4, 18.4)
CLEAR = (FOOT, 6082, 9075, 9018, 9047, 10027)
# those of the twelfth level are waited for a step back, at these places: a unit that goes after them meets the next with the first
AWAIT = {9075: (377.3, -172.2, -9.9), 9018: (384.5, -172.9, -9.9), 9047: (393.5, -172.0, -8.7)}
AWAIT_MOST, CLEAR_MOST = 1800, 5400     # for so many ticks at most, and at the other goals
CLEAR_NEAR, CLEAR_HIGH, CLEAR_FOR = 14.0, 4.0, 90   # near: so far, so high; and nobody for so many ticks is enough
ENDLESS = 280                   # the script that sends them from then on: once it runs there is nothing to wait for
PAST = (8042, 8045, "back11", 10033, 11055, 6089)
HALL = PAST[-1]                 # the volume of the hall of the last fight
BELOW = {10033: 40.0}           # the stretch to this one is the yard under this height
FAR, UP, DOWN = 9.0, 2.4, 2.0   # so far off, and so far above or below the unit, the car is in reach
ARM = 1.6                       # a guard so near is struck at before the way goes on
BLADES, BLADES_NEAR = 149, 5.5  # this squad, a pair with blades before the hall, is fought where one of it is so near
HELD = 40                       # on a stretch that is run only by a unit that has come no farther for so many ticks
GIVE_UP, PAUSE = 400, 200       # ticks the car may be in reach and not be boarded before the guards count again, and then till the next try
BLOW = 14                       # ticks between two presses for a blow on the car


def step_now(driver):
    """The step of the last fight's boarding, when the driver is at it, or None."""
    step = step_at(driver, GOAL) if driver.s.get("later") and goal_now(driver) == GOAL else None
    return step if step and step[0] == STEP else None


def chief(driver, pos):
    """The opponent on the car: (where the middle of it is, its body and shield or None), or None."""
    step, reads = step_now(driver), driver.s.get("reads_now")
    if step is None or reads is None or pos is None:
        return None
    return min(((driver.middle_of_actor(reads, a), a[5] if len(a) > 5 else None)
                for a in driver.s.get("actors") or () if a[1] in step[1]), key=lambda c: math.dist(c[0], pos), default=None)


def in_reach(pos, place):
    """Whether a car at a place can be walked up to and boarded from here."""
    return math.dist(place[:2], pos[:2]) <= FAR and -DOWN <= place[2] - pos[2] <= UP


def cleared(driver, tick, pos, goal):
    """Whether nobody has been left near the unit for a while, or it has been at this goal for too long."""
    s = driver.s
    c = s.get("clearing")
    if not c or c["goal"] != goal or c["last"] > tick:
        c = s["clearing"] = {"goal": goal, "since": tick, "last": tick}
    if any(driver.enemy(a[2]) and math.dist(a[3][:2], pos[:2]) <= CLEAR_NEAR and abs(a[3][2] - pos[2]) <= CLEAR_HIGH
           for a in s.get("actors") or ()):
        c["last"] = tick
    return tick - c["last"] >= CLEAR_FOR or tick - c["since"] >= (AWAIT_MOST if goal in AWAIT else CLEAR_MOST) or \
        goal == CLEAR[1] and bool((s.get("later_threads") or {}).get(ENDLESS))


def blades(driver, pos):
    """Whether the pair with blades waits near the unit. No run gets past them, for they are as fast as it is, and two blows
    of theirs are its end: they are fought by the driver's own rules, ways back and all."""
    return goal_now(driver) == HALL and not driver.dry() and any(
        a[1] == BLADES and math.dist(a[3], pos) <= BLADES_NEAR for a in driver.s.get("actors") or ())


def past(driver, pos):
    """Whether the unit is on a stretch that it runs."""
    goal = goal_now(driver) if driver.s.get("later") else None
    return goal in PAST and pos[2] < BELOW.get(goal, math.inf)


def held(driver, tick):
    """Whether a guard at arm's length is struck at: on a stretch that is run only once the unit gets no farther."""
    best = (driver.s.get("later_way") or {}).get("best")
    return goal_now(driver) not in PAST or bool(best) and tick - best[2] >= HELD


def goes_on(driver, tick, pos):
    """Whether the unit goes on and does nothing else at this tick: it is on a stretch that it runs, or the car is in reach,
    and has not been for so long without a boarding that something holds the unit."""
    s, one = driver.s, chief(driver, pos)
    if past(driver, pos):
        return not blades(driver, pos)
    if s.get("seat") or one is None or not in_reach(pos, one[0]):
        s.pop("car_since", None)
        return False
    since = s.get("car_since")
    if since is None or since > tick or tick - since > GIVE_UP + PAUSE:
        since = s["car_since"] = tick
    return tick - since <= GIVE_UP


class Boarding(Rule):
    """The car before all else, and the ways that are run."""

    USES = ("dry", "enemy", "fight", "fight_end", "later_board", "later_go", "later_hunt", "later_level", "later_sample", "later_stop",
            "later_walk", "log", "middle_of_actor", "passed", "restored", "send", "shield", "take", "where")
    NEEDS = ("levels.later.LEVELS", "levels.later.ALL_GOALS")

    @classmethod
    def begin(cls, parts):
        """The goal at the ramp's foot put into the driver's list of the ninth level."""
        later = parts.levels.later
        level = later.LEVELS.get(LEVEL)
        if level is not None and FOOT not in level["goals"] and BEFORE in level["goals"]:
            i = level["goals"].index(BEFORE) + 1
            level["goals"] = level["goals"][:i] + (FOOT,) + level["goals"][i:]
            later.ALL_GOALS = tuple(goal for one in later.LEVELS.values() for goal in one["goals"])
            level["waits"][FOOT] = (("fall", FOOT_AT + (1.5,), ("near", FOOT_AT, 0.5), ("ticks", 600)),)
        return True

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        self.s["reads_now"] = reads
        one = chief(self, pos) if tick is not None else None
        if one:
            self.tell_chief(tick, pos, one)
        return super().later_sample(seconds, tick, reads, scripts, pos, fw)

    def tell_chief(self, tick, pos, one):
        """The opponent's strength to the log, as it changes."""
        s, (place, left) = self.s, one
        was = s.get("chief_said")
        if left is not None and (was is None or was[0] > tick or tick - was[0] >= 300 or
                                 tick - was[0] >= 15 and abs(left - was[1]) >= 0.05):
            s["chief_said"] = (tick, left)
            self.log("t%d the one on the car: %.2f of body and shield, %.1f away and %+.1f high%s" % (
                tick, left, math.dist(place[:2], pos[:2]), place[2] - pos[2], ", the unit on it" if s.get("seat") else ""))

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        at = AWAIT.get(goal)
        # (a unit that a checkpoint has put far beyond the place does not go back there)
        if goal in CLEAR and not (at and math.dist(at, pos) > CLEAR_NEAR) and not cleared(self, tick, pos, goal):
            if at and math.dist(at, pos) > 1.0:
                self.later_go(seconds, tick, reads, pos, fw, ("await", goal), {"point": at})
            elif at or not self.later_hunt(seconds, tick, reads, pos, fw, CLEAR_NEAR):
                self.later_stop()
        elif goal == FOOT and pos[2] > FOOT_AT[2] + 1.0:
            self.later_stop()                   # (up the ramp after the last of them)
            self.passed(seconds, tick, pos, "it is up already")
        else:
            super().later_walk(seconds, tick, reads, pos, fw, goal)

    def later_board(self, seconds, tick, reads, pos, fw, squads):
        s = self.s
        if step_now(self) is None or not s.get("seat"):
            super().later_board(seconds, tick, reads, pos, fw, squads)
            return
        if not s.get("later_on") or s["later_on"] > tick:
            s["later_on"] = tick
            self.log("%.1f s t%d: on the car, seat %d, at %s" % (seconds, tick, s["seat"]["seat"], self.where(pos)))
        if not 0 <= tick - s.get("blow_at", -1000) < BLOW:
            s["blow_at"] = tick
            stand_still(self, "+0 press b-button 4t")

    def leave_fight(self, tick, why):
        if (self.s.get("fight") or {}).get("on"):
            self.fight_end(tick, why)
        return False

    def fight(self, seconds, tick, pos, fw, *more, **named):
        s, step = self.s, step_now(self)
        if step and s.get("seat"):
            return self.leave_fight(tick, "on the car")     # (nothing but the blows, whoever fires at it: it has five seconds)
        beside = any(self.enemy(a[2]) and math.dist(a[3], pos) <= ARM
                     for a in s.get("actors") or () if not step or a[1] not in step[1])
        if goes_on(self, tick, pos) and not (beside and held(self, tick)):
            return self.leave_fight(tick, "the way goes on")
        return super().fight(seconds, tick, pos, fw, *more, **named)

    def shield(self, seconds, tick, pos, fw):
        # (the way back leads through the same guards, and the car is gone when the unit comes again)
        if goes_on(self, tick, pos) or step_now(self) and self.s.get("seat"):
            for k in ("retreat", "return"):
                self.s.pop(k, None)
            return False
        return super().shield(seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        # (after a set back before the hall it stands until its shield is full, as anywhere)
        if step_now(self) and goes_on(self, tick, pos):
            self.s.pop("restored", None)
            return False
        return super().restored(seconds, tick, pos)

    def take(self, tick, pos, fw):
        return not goes_on(self, tick, pos) and super().take(tick, pos, fw)
