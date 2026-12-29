"""port/winplay/driver_rules/stretches.py: choose when to run, fight or wait in the later levels.

The choice depends on how the level's scripts bring in enemies. Run past them when reaching the next volume
stops reinforcements (PAST). Elsewhere, clear nearby enemies before moving on (CLEAR). At some of those
goals, wait a step back before pursuing them (AWAIT). Where a level's step tells the unit to keep to a place, it
normally runs back when more than BACK away."""

import math

from winplay.driver_rules import Rule, at_arm, goal_now, leave_fight, no_way_back, step_at
from winplay.driver_rules.arms import UNSEEN, few
from winplay.driver_rules.boarding import FOOT

HALL = 6089                     # the goal for volume 89 in the hall of the ninth level's last fight
# the goals the unit runs to, fighting only what holds it up; beside them the level's scripts that send the enemies in
PAST = {
    HALL,
    "sill10", "down10f", 7035,      # the tenth level's far landing (293),
    "down10g", 7040, "down10h",     # and the end of the hall behind it (301)
    8067, 8034, 8035, 8036, 8072,   # the eleventh level's front, where one squad comes again and again (190),
    8042, 8045, "back11",           # its open ground, under guns that the unit cannot reach,
    "land11", 8015,                 # and the way off its car at the end: the squad that rode along need not be beaten
    9055,                           # the twelfth's last room, whose fight has been outlasted
    10026, 10033, 10034,            # the thirteenth's way out to its yard (138), the yard, and the slope behind it (107)
    11005, 11006, 11010, 11055,     # the fourteenth's first rooms, before more come after 25 seconds there (233); and its last
}
BELOW = {10033: 40.0}           # Run to the yard only below this height.
HELD = 40                       # ticks without progress before fighting up close, or waiting for a route before fighting
BLADES, BLADES_NEAR = 149, 5.5  # squad with blades before the ninth level's hall and the distance to fight them

ENDS = 6082                     # Stop clearing this goal when ENDLESS starts.
ENDLESS = 280                   # script that keeps sending enemies
# the goals before which whoever is near is beaten first. On the eighth level's terrace each of four volumes sends in the next
# group (script 279), and the game makes no checkpoint while one of them sees the unit
TERRACE = (5048, 5049, 5050, 5051)
CLEAR = TERRACE + (FOOT, ENDS, 7039, 9075, 9018, 9047, 10027)
# Wait back from these goals. On level 12, pursuing one group too soon brings the next into the fight.
# On level 10, script 301 sends more enemies while somebody is in the volume or the one behind it.
AWAIT = {9075: (377.3, -172.2, -9.9), 9018: (384.5, -172.9, -9.9),
         9047: (393.5, -172.0, -8.7), 7039: (-202.6, 118.0, -5.4)}
AWAIT_MOST, CLEAR_MOST = 1800, 5400     # ticks before pursuit begins and total ticks allowed for clearing
NEAR, HIGH, QUIET = 14.0, 4.0, 90       # horizontal distance, height difference and ticks without a nearby enemy
TAKEN = 7.0                             # a waiting place with an armoured enemy so near is not used
AHEAD = 20.0                            # outer distance from the waiting place for skipping the shield wait after a restore

THERE = 1.0                     # so near its waiting place (AWAIT) the unit stands still
BACK = 6.0                      # from farther than this it runs back to the place that a level's step tells it to keep to


def blades(driver, pos):
    """Whether to fight the blades before the hall. Either one within reach is enough if the unit has ammunition.
    They can keep up with the unit and kill it in two blows, so allow the usual fight and retreat."""
    return goal_now(driver) == HALL and not driver.dry() and any(
        a.squad == BLADES and math.dist(a.place, pos) <= BLADES_NEAR for a in driver.s.get("actors") or ())


def out_of_place(driver, pos):
    """Whether the unit still has to get back to the place it is to keep to."""
    step = step_at(driver, goal_now(driver)) if driver.s.get("later") else None
    return bool(step) and step[0] == "keep" and math.dist(step[1], pos) > BACK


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
    """Whether to run past enemies. A runner held up at arm's length can still fight."""
    if no_way_yet(driver, tick):
        return False
    goal = goal_now(driver) if driver.s.get("later") else None
    if out_of_place(driver, pos):
        return goal not in UNSEEN or not arms_first(driver, tick)
    return goal in PAST and pos[2] < BELOW.get(goal, math.inf) and not blades(driver, pos) and not arms_first(driver, tick)


def held_up(driver, tick):
    """Whether a unit that runs has got no farther for a while."""
    best = (driver.s.get("later_way") or {}).get("best")
    return bool(best) and tick - best.tick >= HELD


def keeps_from_going_on(driver, tick, pos, a):
    """Whether somebody near is a reason to stay: an enemy that can be beaten, unless the hunt has given it up, as one behind
    a wall, and it does not see the unit either."""
    s, left_for = driver.s, driver.parts.later_steps.LEFT_FOR
    given_up = 0 <= tick - s.get("later_left", {}).get(a.record, -left_for) < left_for
    return driver.enemy(a.team) and a.squad not in s.get("armoured", ()) and math.dist(a.place[:2], pos[:2]) <= NEAR and \
        abs(a.place[2] - pos[2]) <= HIGH and (not given_up or driver.sees(a))


def cleared(driver, tick, pos, goal):
    """Whether to move on. Stop clearing after QUIET ticks with nobody near who keeps the unit there, at the time limit,
    or when endless reinforcements start at ENDS. Skip clearing if the unit starts far from its waiting point."""
    s = driver.s
    c = s.get("clearing")
    if not c or c["goal"] != goal or c["last"] > tick:
        beyond = goal in AWAIT and math.dist(AWAIT[goal], pos) > NEAR
        c = s["clearing"] = {"goal": goal, "since": tick, "last": tick, "beyond": beyond}
    if any(keeps_from_going_on(driver, tick, pos, a) for a in s.get("actors") or ()):
        c["last"] = tick
    return c["beyond"] or tick - c["last"] >= QUIET or tick - c["since"] >= CLEAR_MOST or \
        goal == ENDS and bool((s.get("later_threads") or {}).get(ENDLESS))


def waiting_place(driver, tick, goal):
    """The place a step back at which the unit waits before this goal, or None: there is none, it has waited long enough, or
    armoured enemies are there, who do not go away again."""
    at, s = AWAIT.get(goal), driver.s
    if at is None or tick - s["clearing"]["since"] >= AWAIT_MOST or any(
            a.squad in s.get("armoured", ()) and math.dist(a.place, at) <= TAKEN for a in s.get("actors") or ()):
        return None
    return at


class Stretches(Rule):
    """The driver's walk, fight and shield on those stretches."""

    USES = ("calm", "dry", "enemy", "fight", "fight_end", "later_go", "later_hunt", "later_level", "later_stop", "later_walk",
            "restored", "sees", "shield", "take")
    NEEDS = ("enemies.SWARM", "later_steps.LEFT_FOR")

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        # Walk toward the goal once the area is clear. Until then, wait at the
        # assigned position or hunt nearby enemies. A run already underway,
        # such as a run past armored enemies, continues without stopping.
        if runs(self, tick, pos):
            # A run does not turn back for a weapon: without this, Arms.later_walk could go to the one it found.
            # At a goal of PAST, runs() is False while arms_first wants that weapon.
            self.s["loose"] = None
        # A grenade in reach comes before the wait.
        if goal not in CLEAR or cleared(self, tick, pos, goal) or "rush" in self.s or self.s.get("bomb"):
            super().later_walk(seconds, tick, reads, pos, fw, goal)
            return
        at = waiting_place(self, tick, goal)
        if at and math.dist(at, pos) > THERE:
            self.later_go(seconds, tick, reads, pos, fw, ("await", goal), {"point": at})
        elif at or not self.later_hunt(seconds, tick, reads, pos, fw, NEAR):
            self.later_stop()

    def fight(self, seconds, tick, pos, fw, *more, **named):
        # While running, end the fight and return False to keep moving unless the unit
        # is stuck with an enemy at arm's length. Ignore swarms for this test.
        # Their small creatures burst on contact with the unit and keep coming.
        if runs(self, tick, pos) and not (at_arm(self, pos, (self.parts.enemies.SWARM,)) and held_up(self, tick)):
            return leave_fight(self, tick, "the way goes on")
        return super().fight(seconds, tick, pos, fw, *more, **named)

    def shield(self, seconds, tick, pos, fw):
        # While running, cancel the shield retreat and the return trip.
        # The way back leads through the same enemies. False lets the driver keep moving.
        return no_way_back(self) if runs(self, tick, pos) else super().shield(seconds, tick, pos, fw)

    def restored(self, seconds, tick, pos):
        # After a restore, skip the shield wait if the unit must run back to a place it has to hold.
        # Also skip it more than THERE and at most AHEAD from the waiting place, in any direction.
        # The next enemies can already be upon the unit there.
        ahead = self.s.get("later") and THERE < math.dist(AWAIT.get(goal_now(self), pos), pos) <= AHEAD
        if out_of_place(self, pos) or ahead:
            self.s.pop("restored", None)
            return False
        return super().restored(seconds, tick, pos)

    def take(self, tick, pos, fw):
        return not runs(self, tick, pos) and super().take(tick, pos, fw)
