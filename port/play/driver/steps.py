"""The feet in a fight: steps from side to side under fire, back from an enemy too near, up to one for a blow, and past
a friend in the line of fire."""
import collections
import math

from driver import levels
from driver.geometry import SPEED, flat, heading
from driver.look import move_stick
from driver.pace import TICKS_PER_SECOND

STEP, DODGE = 10, 16        # the ticks of a step, and of one to the side under fire
# After a dodge the stick stays down a little longer. Aim predicts the return step before release.
DODGE_EXTRA_TICKS, REVERSAL_DELAY = 6, 3
FRIEND_WAIT = 30            # ticks before stepping past a friend in the line of fire
STEP_WIDE, DODGE_WIDE = 0.6, 1.15           # and how far each goes
STUCK = 0.2                 # a step that moved the unit less than this met a wall
Move = collections.namedtuple("Move", "second vx vy")       # what the feet do from a second on, for the aim


def move_command(way, yaw):
    """Return the move-stick command for a world direction in radians and a view yaw in degrees."""
    off = way - math.radians(yaw)
    return "stick left %.3f %.3f" % move_stick(-math.sin(off), math.cos(off))


def project_step(pos, way, reach):
    """Return the endpoint of a horizontal step of length reach in world direction way, in radians."""
    return pos[0] + reach * math.cos(way), pos[1] + reach * math.sin(way), pos[2]


class Steps:
    """One step at a time, in f["step"]: the tick and the place it began at, its way in the world, and what it is
    for."""

    def begin_step(self, f, tick, pos, way, **what):
        f["step"] = dict(t0=tick, way=way, **what)
        f["step"]["from"] = pos

    @staticmethod
    def step_over(f, pos, tick):
        """The last step forgotten once it is over. Where it met a wall, another way is favored for a later step."""
        st = f.get("step")
        if not st or tick < st["t0"] + (DODGE if st.get("dodge") else STEP):
            return
        stuck = flat(pos, st["from"]) < STUCK
        if st.get("dodge"):
            f["side"] = -f.get("side", 1) if stuck else f.get("side", 1)
        elif st.get("aside"):
            f["aside"] = -st["aside"] if stuck else st["aside"]
        else:
            f["blocked"] = (f.get("blocked", 0) + 1) % 4 if stuck else 0
        f.pop("step")

    @staticmethod
    def step_lines(f, tick, yaw):
        """The move stick for the step under way, its way kept in the world as the view turns. It is let go of in the
        first sample without one: the lines of that sample take away the end that was sent with the step."""
        st, moved = f.get("step"), f.get("stepping")
        f["stepping"] = bool(st)
        if not st:
            return [(0, "stick left 0 0")] if moved else []
        duration = DODGE + DODGE_EXTRA_TICKS if st.get("dodge") else STEP
        return [(0, move_command(st["way"], yaw)),
                (max(1, st["t0"] + duration - tick), "stick left 0 0")]

    def has_trail_footing(self, to):
        """Return True if the unit has stood near the proposed endpoint at about the same height."""
        return any(flat(to, p) <= 0.5 and abs(p[2] - to[2]) <= 0.6 for p in self.s.get("trail") or ())

    def has_floor(self, place):
        """Whether there is floor at a place of the world, and for a push that goes a little too far: on the towers' narrow
        floors and on the ledge before the fifth level's platform. True elsewhere."""
        if self.level in (6, 7):
            return self.tower_footing(place)
        if self.goal == "aboard5" and self.s.get("on_deck") is None:
            return self.platform_footing(place, 1.0) is not False
        return True

    def footing(self, pos, way, reach=STEP_WIDE):
        """Whether a step from pos along way (radians, in the world) has footing where an edge is near. The level's
        floors are checked at reach, the unit's trail usually at STEP_WIDE."""
        if self.level in (6, 7):
            return self.tower_footing(project_step(pos, way, reach))
        if self.s.get("later"):
            return self.later_footing(pos, way, reach)
        if self.goal not in levels.EDGES:
            return True
        if self.goal == "aboard5":
            to = project_step(pos, way, reach)
            known = self.platform_footing(to, reach)
            if known is not None:
                return known
        else:
            to = project_step(pos, way, STEP_WIDE)
        return self.has_trail_footing(to)

    def step_back(self, f, place, pos, tick):
        """A step away from an enemy at place, or to one side where the last one met a wall; none where no way
        of three has a footing. On a car the step back to its middle line, wherever the enemy is: they push."""
        away = heading(pos, self.back_to_middle(pos)) if self.middle_line() else heading(place, pos)
        turn = (0.0, 90.0, -90.0, 0.0)[f.get("blocked", 0)]
        for t in (turn, 0.0, 90.0, -90.0):
            if self.footing(pos, away + math.radians(t)):
                self.begin_step(f, tick, pos, away + math.radians(t))
                f["steps"] += 1
                return

    def step_up(self, f, tick, pos, a):
        """A step toward the enemy a, for a blow."""
        self.begin_step(f, tick, pos, heading(pos, a.place), aside=f.get("aside", 1))
        f["charges"] = f.get("charges", 0) + 1
        if f["charges"] == 1:
            self.log("t%d actor %d stands after %d full bursts%s: up to it for a blow" % (
                tick, a.record, int(f.get("worked", 0)), ", both weapons dry" if self.dry() else ""))

    def step_past(self, f, tick, pos, yaw):
        """A step to one side, out of the line behind a friend; to the other where that one has no footing, and none
        where neither has."""
        # If the friend still blocks the shot, wait only half as long before trying again.
        f["held"] = tick - FRIEND_WAIT // 2
        side = f.get("aside", 1)
        for aside in (side, -side):
            way = math.radians(yaw - 90.0 * aside)
            if self.footing(pos, way):
                self.begin_step(f, tick, pos, way, aside=aside)
                f["steps"] += 1
                return

    def dodge(self, f, tick, pos, d, a):
        """Start a sideways dodge under fire when the enemy is far enough away and there is footing.
        Step at a right angle to the direction of the enemy. Favor a return toward the starting line
        when the unit has moved away from it. Store the predicted motion and reversal in f["moves"]
        so the aim can account for them. The next dodge gets its own check for footing."""
        s = self.s
        home = f.setdefault("home", pos)
        vitality = s.get("vitality")
        now = vitality.body + vitality.shield if vitality else 2.0
        f["lost"], f["whole"] = f.get("lost", 0.0) + max(0.0, f.get("whole", now) - now), now
        if f.get("step"):
            return
        f["moves"] = [move for move in f.get("moves", []) if move.second <= self.now]
        if d <= self.o["step_away"] or tick - s.get("hit_at", -10000) > 100:
            return
        way = heading(pos, a.place)
        beside = math.sin(heading(pos, home) - way) * flat(home, pos)
        side = f["side"] = -f.get("side", 1) if abs(beside) < 0.35 else (1 if beside > 0 else -1)
        way += math.radians(90.0 * side)
        if not self.footing(pos, way, DODGE_WIDE):
            return
        self.begin_step(f, tick, pos, way, dodge=True)
        f["dodges"] += 1
        pace = self.running_pace()
        begins = self.now + self.felt_after(pace)
        fast = SPEED * TICKS_PER_SECOND * min(1.0, pace / TICKS_PER_SECOND)
        vx, vy = fast * math.cos(way), fast * math.sin(way)
        f["moves"] = [move for move in f["moves"] if move.second < begins][-3:] + [
            Move(begins, vx, vy), Move(begins + (DODGE + REVERSAL_DELAY) / pace, -vx, -vy)]
