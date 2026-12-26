"""port/winplay/driver_rules/stretches.py: how the later levels' hard stretches are passed: run, cleared, waited for or outlasted.

What is right at a place depends on what the level's script does there, which no fight shows. Where it sends in new enemies until
the player has reached the next volume, a unit that stands and fights is only given more of them: it has to run (PAST). Where
those behind come with each step, or without an end, whoever is near is beaten first (CLEAR); or waited for a step back, and
only then gone after (AWAIT). And one fight is over after a time whoever is left: it is outlasted (HOLD_OUT)."""

import math

from winplay.driver_rules import Rule, at_arm, goal_now, leave_fight, no_way_back
from winplay.driver_rules.arms import few
from winplay.driver_rules.boarding import FOOT

HALL = 6089                     # the volume of the hall of the ninth level's last fight
# the goals the unit runs to, fighting only what holds it up; beside them the level's scripts that send the enemies in
PAST = {
    HALL,
    "sill10", "down10f", 7035,      # the tenth level's far landing (293),
    "down10g", 7040, "down10h",     # and the end of the hall behind it (301)
    8042, 8045, "back11",           # the eleventh's open ground, under guns that the unit cannot reach
    9055,                           # the twelfth's last room, whose fight has been outlasted
    10026, 10033, 10034,            # the thirteenth's way out to its yard (138), the yard, and the slope behind it (107)
    11005, 11006, 11010, 11055,     # the fourteenth's first rooms, before more come after 25 seconds there (233); and its last
}
BELOW = {10033: 40.0}           # the yard is what lies under this height on the way to that one
HELD = 40                       # ticks without coming any farther before the unit strikes at who is at arm's length, or without a way
BLADES, BLADES_NEAR = 149, 5.5  # this squad, a pair with blades before the ninth level's hall, is fought where one of it is so near

ENDS = 6082                     # behind this one they come without an end once
ENDLESS = 280                   # this script runs: then there is nothing to wait for
# the goals before which whoever is near is beaten first
CLEAR = (FOOT, ENDS, 7039, 9075, 9018, 9047, 10027)
# and the places a step back at which the unit waits for them: on the twelfth level one that goes after them at once meets the next
# with the first; on the tenth more come only while somebody is in that volume or the one behind it (script 301)
AWAIT = {9075: (377.3, -172.2, -9.9), 9018: (384.5, -172.9, -9.9), 9047: (393.5, -172.0, -8.7), 7039: (-202.6, 118.0, -5.4)}
AWAIT_MOST, CLEAR_MOST = 1800, 5400     # for so many ticks at most, then those near who stay away are gone after; and so many in all
NEAR, HIGH, QUIET = 14.0, 4.0, 90       # near: so far, so high; and nobody for so many ticks is enough

# the twelfth level's last fight is over once one of its two groups has fallen, and after ten minutes in any case (the level's
# script 425). The unit goes back to where it waited for the hall's last group: the bridge there lies lower than the sill of the
# room's only doorway, so nobody inside sees it, and who comes out comes singly
HOLD_OUT = {"last12": AWAIT[9018]}
THERE, BACK = 1.0, 6.0          # so near such a place the unit stands; from farther than this it runs back to it


def blades(driver, pos):
    """Whether the pair with blades waits near the unit. No run gets past them, for they are as fast as it is, and two blows
    of theirs are its end: they are fought by the driver's own rules, ways back and all."""
    return goal_now(driver) == HALL and not driver.dry() and any(
        a[1] == BLADES and math.dist(a[3], pos) <= BLADES_NEAR for a in driver.s.get("actors") or ())


def out_of_place(driver, pos):
    """Whether the unit still has to get back to where it holds out."""
    at = HOLD_OUT.get(goal_now(driver)) if driver.s.get("later") else None
    return at is not None and math.dist(at, pos) > BACK


def arms_first(driver, tick):
    """Whether the unit, with next to nothing left to fire, has found a weapon and has the peace to fetch it: at the end of a
    run somebody may stand in the way."""
    return (driver.dry() or few(driver)) and bool(driver.s.get("loose")) and driver.calm(tick)


def no_way_yet(driver, tick):
    """Whether the unit has stood for a while because the planner still works at its way, as it does on a busy machine."""
    way = driver.s.get("later_way")
    return bool(way) and way.get("way") is None and tick - way.get("asked_at", tick) >= HELD and \
        way.get("ask") not in driver.s["planner"].answers


def runs(driver, tick, pos):
    """Whether the unit runs here, and does nothing else."""
    if no_way_yet(driver, tick):
        return False
    if out_of_place(driver, pos):
        return True
    goal = goal_now(driver) if driver.s.get("later") else None
    return goal in PAST and pos[2] < BELOW.get(goal, math.inf) and not blades(driver, pos) and not arms_first(driver, tick)


def held_up(driver, tick):
    """Whether a unit that runs has got no farther for a while."""
    best = (driver.s.get("later_way") or {}).get("best")
    return bool(best) and tick - best[2] >= HELD


def cleared(driver, tick, pos, goal):
    """Whether nobody has been left near the unit for a while, or it has been at this goal for too long. One that a checkpoint
    has put far beyond the place to wait at does not go back there."""
    s = driver.s
    c = s.get("clearing")
    if not c or c["goal"] != goal or c["last"] > tick:
        beyond = goal in AWAIT and math.dist(AWAIT[goal], pos) > NEAR
        c = s["clearing"] = {"goal": goal, "since": tick, "last": tick, "beyond": beyond}
    if any(driver.enemy(a[2]) and math.dist(a[3][:2], pos[:2]) <= NEAR and abs(a[3][2] - pos[2]) <= HIGH
           for a in s.get("actors") or ()):
        c["last"] = tick
    return c["beyond"] or tick - c["last"] >= QUIET or tick - c["since"] >= CLEAR_MOST or \
        goal == ENDS and bool((s.get("later_threads") or {}).get(ENDLESS))


class Stretches(Rule):
    """The driver's walk, fight and shield on those stretches."""

    USES = ("calm", "dry", "enemy", "fight", "fight_end", "later_go", "later_hunt", "later_stop", "later_walk", "restored", "shield",
            "take")

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        if goal not in CLEAR or cleared(self, tick, pos, goal):
            super().later_walk(seconds, tick, reads, pos, fw, goal)
            return
        at = AWAIT.get(goal) if tick - self.s["clearing"]["since"] < AWAIT_MOST else None
        if at and math.dist(at, pos) > THERE:
            self.later_go(seconds, tick, reads, pos, fw, ("await", goal), {"point": at})
        elif at or not self.later_hunt(seconds, tick, reads, pos, fw, NEAR):
            self.later_stop()

    def later_hunt(self, seconds, tick, reads, pos, fw, *reach):
        # (while a level's list only says to wait, the driver goes after whoever is left)
        goal = goal_now(self)
        if goal not in HOLD_OUT:
            return super().later_hunt(seconds, tick, reads, pos, fw, *reach)
        if math.dist(HOLD_OUT[goal], pos) <= THERE:
            return False                        # (nobody to go to: it stands)
        self.later_go(seconds, tick, reads, pos, fw, ("await", goal), {"point": HOLD_OUT[goal]})
        return True

    def fight(self, seconds, tick, pos, fw, *more, **named):
        if runs(self, tick, pos) and not (at_arm(self, pos) and held_up(self, tick)):
            return leave_fight(self, tick, "the way goes on")
        return super().fight(seconds, tick, pos, fw, *more, **named)

    def shield(self, seconds, tick, pos, fw):
        # (the way back leads through the same enemies)
        return no_way_back(self) if runs(self, tick, pos) else super().shield(seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        # (after a set back the unit stands until its shield is full, but not in sight of those it is to hide from)
        if out_of_place(self, pos):
            self.s.pop("restored", None)
            return False
        return super().restored(seconds, tick, pos)

    def take(self, tick, pos, fw):
        return not runs(self, tick, pos) and super().take(tick, pos, fw)
