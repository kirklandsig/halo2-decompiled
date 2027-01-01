"""port/winplay/driver_rules/boarding.py: the fight that is won by boarding a car.

The ninth level ends with an opponent that floats round the hall on a car of its own, and guards come without an end as long
as it is there. By the level's script the fight is won when a player sits on the car and the opponent has no strength left
but what it cannot lose; the script looks every 30 ticks, for 150 after it has seen the player there. Then the player is
thrown off, and a new opponent comes, whole again. So it is won in one ride or not at all. When the car is low and near,
the unit tries to board it even with a falling shield. A guard at arm's length allows an ordinary fight. The driver
pauses this priority between attempts. On board it leaves BLOW_EVERY ticks or more between blows. While the car is away the
driver fights as it does elsewhere."""

import math

from winplay.driver_rules import Rule, at_arm, goal_now, leave_fight, no_way_back, stand_still, step_at

LEVEL = 112                     # the ninth level, by its count of trigger volumes
GOAL, STEP = "board9", "board"  # the driver's name for its last fight, and the word of its step

# The ramp up to that fight has rails, and the driver's own way leads against their end: a goal of ours beside the ramp's foot,
# after the volume before it, leads round them
BEFORE, FOOT = 6080, "foot9"
FOOT_AT = (-9.0, 128.4, 18.4)
FOOT_APPROACH_RADIUS = 1.5      # target radius passed to the route planner
FOOT_GOAL_RADIUS = 0.5
FOOT_PASSED_ABOVE = 1.0         # height above the ramp's foot beyond which the unit skips that goal
FOOT_TIMEOUT_TICKS = 600

# the car is in reach
REACH_FAR = 9.0                 # when it is no farther off than this horizontally,
REACH_UP, REACH_DOWN = 2.4, 2.0     # and no more than so far above or below the unit
TRY_TICKS = 400                 # in reach for so long and not boarded, the guards count again,
TRY_PAUSE = 200                 # for so long, until the next try
BLOW_EVERY = 14                 # ticks between two presses for a blow on the car
CHIEF_REPORT = 300              # ticks between reports even if the opponent's strength stays the same
CHIEF_CHANGE_TICKS = 15         # minimum ticks between reports of a change
CHIEF_CHANGE = 0.05             # minimum change in body and shield together to report early


def step_now(driver):
    """The step of the last fight's boarding, when the driver is at it, or None."""
    step = step_at(driver, GOAL) if driver.s.get("later") and goal_now(driver) == GOAL else None
    what, *_ = step or (None,)
    return step if what == STEP else None


def chief(driver, pos):
    """The opponent on the car: (where the middle of it is, its body and shield or None), or None."""
    step, reads = step_now(driver), driver.s.get("reads_now")
    if step is None or reads is None or pos is None:
        return None
    _, squads, *_ = step
    return min(((driver.middle_of_actor(reads, a), a.left)
                for a in driver.s.get("actors") or () if a.squad in squads), key=lambda c: math.dist(c[0], pos), default=None)


def in_reach(pos, place):
    """Whether the car is within the distance and height limits for a boarding attempt."""
    return math.dist(place[:2], pos[:2]) <= REACH_FAR and -REACH_DOWN <= place[2] - pos[2] <= REACH_UP


def car_first(driver, tick, pos):
    """Return True while the unit should try to board a car within reach.
    Keep priority through tick offset TRY_TICKS. If still in reach, pause for TRY_PAUSE ticks before retrying.
    During an attempt, fight() still lets the unit strike a guard at arm's length."""
    s, (place, _) = driver.s, chief(driver, pos) or (None, None)
    if s.get("seat") or place is None or not in_reach(pos, place):
        s.pop("car_since", None)
        return False
    since = s.get("car_since")
    if since is None or since > tick or tick - since > TRY_TICKS + TRY_PAUSE:
        since = s["car_since"] = tick
    return tick - since <= TRY_TICKS


class Boarding(Rule):
    """Gives boarding the car priority over ordinary fights and retreats, then strikes repeatedly while aboard."""

    USES = ("enemy", "fight", "fight_end", "later_board", "later_level", "later_sample", "later_stop", "later_walk", "log",
            "middle_of_actor", "passed", "restored", "send", "shield", "take", "where")
    NEEDS = ("levels.later.LEVELS", "levels.later.ALL_GOALS")

    @classmethod
    def begin(cls, parts):
        """Add a goal at the foot of the ninth level's ramp if the preceding goal exists and the new one is missing.
        Its one step, "fall", walks to FOOT_AT until the unit is near it or the time is over.
        The driver skips the goal if the unit is more than FOOT_PASSED_ABOVE above the foot.
        port/play/driver/levels/later.py lists the words of the steps.
        Return True to include the boarding rule even when the list needs no change or the level is absent."""
        later = parts.levels.later
        level = later.LEVELS.get(LEVEL)
        if level is not None and FOOT not in level["goals"] and BEFORE in level["goals"]:
            i = level["goals"].index(BEFORE) + 1
            level["goals"] = level["goals"][:i] + (FOOT,) + level["goals"][i:]
            later.ALL_GOALS = tuple(goal for one in later.LEVELS.values() for goal in one["goals"])
            approach = FOOT_AT + (FOOT_APPROACH_RADIUS,)
            level["waits"][FOOT] = (("fall", approach, ("near", FOOT_AT, FOOT_GOAL_RADIUS), ("ticks", FOOT_TIMEOUT_TICKS)),)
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
        last, said = s.get("chief_said") or (None, None)
        if left is not None and (last is None or last > tick or tick - last >= CHIEF_REPORT or
                                 tick - last >= CHIEF_CHANGE_TICKS and abs(left - said) >= CHIEF_CHANGE):
            s["chief_said"] = (tick, left)
            self.log("t%d the one on the car: %.2f of body and shield, %.1f away and %+.1f high%s" % (
                tick, left, math.dist(place[:2], pos[:2]), place[2] - pos[2], ", the unit on it" if s.get("seat") else ""))

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        if goal == FOOT and pos[2] > FOOT_AT[2] + FOOT_PASSED_ABOVE:
            self.later_stop()                   # already above the foot of the ramp
            self.passed(seconds, tick, pos, "it is up already")
        else:
            super().later_walk(seconds, tick, reads, pos, fw, goal)

    def later_board(self, seconds, tick, reads, pos, fw, squads):
        s = self.s
        if step_now(self) is None or not s.get("seat"):
            super().later_board(seconds, tick, reads, pos, fw, squads)
            return
        if not s.get("on_car_since") or s["on_car_since"] > tick:
            s["on_car_since"] = tick
            self.log("%.1f s t%d: on the car, seat %d, at %s" % (seconds, tick, s["seat"]["seat"], self.where(pos)))
        if not 0 <= tick - s.get("blow_at", -1000) < BLOW_EVERY:
            s["blow_at"] = tick
            stand_still(self, "+0 press b-button 4t")

    def fight(self, seconds, tick, pos, fw, *more, **named):
        s, (step, squads, *_) = self.s, step_now(self) or (None, ())
        if step and s.get("seat"):
            return leave_fight(self, tick, "on the car")    # (nothing but the blows, whoever fires at it: it has five seconds)
        if car_first(self, tick, pos) and not at_arm(self, pos, squads):
            return leave_fight(self, tick, "the car comes first")
        return super().fight(seconds, tick, pos, fw, *more, **named)

    def shield(self, seconds, tick, pos, fw):
        # Cancel the shield retreat and return False so the driver can keep boarding or striking from the car.
        # A retreat might take the unit back through the guards and out of reach of the car.
        if car_first(self, tick, pos) or step_now(self) and self.s.get("seat"):
            return no_way_back(self)
        return super().shield(seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        # Cancel the wait after a checkpoint restore and return False while boarding takes priority.
        # Otherwise leave the wait to the other rules and the driver.
        if car_first(self, tick, pos):
            self.s.pop("restored", None)
            return False
        return super().restored(seconds, tick, pos)

    def take(self, tick, pos, fw):
        return not car_first(self, tick, pos) and super().take(tick, pos, fw)
