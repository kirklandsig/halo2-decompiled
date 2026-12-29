"""Play levels eight through fifteen using the goals in driver/levels/later.py.
Start with LaterPlay.later_sample for each reading of the game. LaterPlay.later_walk handles numbered
trigger volumes and sends named waits to LaterPlay.one_step."""
import math
from itertools import chain

from driver import watches
from driver.conditions import At, StepKey, device_value
from driver.geometry import box, center, flat, inside, unit_inside
from driver.later_rides import OFFER
from driver.level_changes import KEPT
from driver.levels import later, level_of, volume_number
from driver.look import LET_GO

# ticks inside a volume before its wait counts as passed: a script asks once a second by default
INSIDE = 45
VOLUME_STEP_TICKS = 12      # of a push toward a volume's center, down from what stands under its top
SHIP, SHIP_GOAL = 86, 6031  # the first ship on level 9 and the first goal after the ride
BEGINS_ANEW = ("again", "lost", "dropped")              # conditions after which a wait goes back to its first step
# the steps that name a target after their action: a place, a route, objects or squads ("wait" and "hold" name none)
WITH_PLACE = ("use", "stand", "keep", "fall", "leap", "spring", "board", "aboard", "take", "fly", "land")
EXACT = ("use", "fall", "leap", "spring")               # steps that lead to one place exactly


def step_parts(step):
    """Split a wait step into (action, target, front, edge, conditions).
    The target can be a place, a route or a group of objects or squads.
    For a control, front gives an offset from its center. For a jump, front gives the starting point.
    A running jump also gives the edge to jump from. Missing target, front and edge values are None."""
    what, *rest = step
    place = rest.pop(0) if what in WITH_PLACE else None
    front = rest.pop(0) if what in ("use", "leap", "spring") and rest and not isinstance(rest[0][0], str) else None
    edge = rest.pop(0) if what == "spring" else None
    return what, place, front, edge, rest


class LaterPlay:
    """The later levels' play. s["later"] is the level's count of volumes, s["later_step"] {goal: (the step of
    its wait, since when)}."""

    def later_level(self):
        return later.LEVELS.get(self.s.get("later"))

    def middle_line(self):
        """Which of x and y stays along the middle of the car that the goal is a stand on, and at what; else None."""
        return self.later_level().get("middle", {}).get(self.goal) if self.s.get("later") else None

    def back_to_middle(self, pos):
        """The place beside the unit on that line."""
        axis, line = self.middle_line()
        return (line, *pos[1:]) if axis == 0 else (pos[0], line, pos[2])

    def later_begin(self, seconds, tick, count, pos, goal=None):
        """The play of one of these levels from a goal on (its first, or the one the resume option names)."""
        s, level = self.s, later.LEVELS[count]
        planner = s.get("planner")
        if planner is not None and planner.volumes != count:
            planner.close()
            planner = None
        for k in [k for k in s if k not in KEPT]:
            del s[k]
        i = level["goals"].index(goal) if goal in level["goals"] else 0
        s.update({"level": level_of(level["thousand"]), "later": count, "play": seconds, "max_tick": tick, "goal": i,
                  "passed": [(g, 0) for g in level["goals"][:i]], "fixed": None, "start_facing_settled": True, "moved_once": True,
                  "origin": (0.0, 0.0, 0.0), "start_facing": 0.0, "planner": planner})
        self.send(["+0 stick left 0 0", "+0 stick right 0 0"])
        self.log("%.1f s: the %s level's play begins (tick %d) at goal %s; the unit at %s" % (
            seconds, level["name"], tick, self.goal, self.where(pos)))
        self.later_watch(level)

    def later_watch(self, level):
        """Sets up the extra reads the driver needs for the level's waits, including the globals, devices,
        moving objects and parked vehicles."""
        want, devices = [], set()
        for step in chain.from_iterable(level["waits"].values()):
            what, about, _, _, conditions = step_parts(step)
            if what == "use" and isinstance(about[0], int):
                want += [x for n in about for x in watches.middle_specs(n)]
            elif what == "aboard":
                want += watches.middle_specs(about[0])
            elif what == "take":
                want += [x for n in about for x in watches.parked_specs(n)] + [OFFER]
            for name, *numbers in conditions:
                if name in ("global", "clear"):
                    want.append(watches.global_spec(numbers[0]))
                elif name == "device":
                    want += watches.device_specs(numbers[0])
                    devices.add(numbers[0])
        self.s["watch_more"], self.later_devices = tuple(want), sorted(devices)

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        """Start a later level or update its readings and pass the sample to Goals.play.
        A change in the volume count starts the level once the tick, position and facing are available.
        On the first update after loading the driver, refresh the watches and discard any old planner
        and its route because the waits and planner may have changed."""
        s, count = self.s, reads.get(watches.VOLUMES)
        if s.get("later") != count:
            if None not in (pos, tick, fw):
                self.later_begin(seconds, tick, count, pos, self.o["resume"]
                                 if later.level_of(self.o["resume"]) == count else None)
            return
        if tick is None:
            return
        if not self.__dict__.get("later_watched"):
            # (these files may have been loaded again, with other waits and another planner)
            self.later_watched = True
            if s.get("planner"):
                s.pop("planner").close()
                self.forget(("later_way", "later_left", "later_foe", "ground", "ground_asked"))
            self.later_watch(later.LEVELS[count])
        s["facing"] = fw
        self.later_ground(tick, reads, pos)
        self.tell_devices(tick, reads)
        self.tell_scripts(tick, scripts)
        self.play(seconds, tick, reads, scripts, pos, fw)

    def tell_devices(self, tick, reads):
        """How far the waits' devices have come, to the log: at a quarter's change and at each end."""
        told = self.s.setdefault("devices_told", {})
        for n in self.later_devices:
            v = device_value(reads, n)
            if v is not None and (abs(v - told.get(n, -9.0)) >= 0.25 or v in (0.0, 1.0) and told[n] != v):
                told[n] = v
                self.log("t%d: device %d at %.2f" % (tick, n, v))

    def tell_scripts(self, tick, scripts):
        """Record scripts with frames in s["later_threads"] and log which began and ended.
        Keep the previous readings if the thread list is missing or empty."""
        s = self.s
        was = s.setdefault("later_threads", {})
        _, running = scripts or (None, None)
        if not running:
            return
        now = s["later_threads"] = {thread.script: len(thread.frames) for thread in running if thread.frames}
        words = ["%s: %s" % (word, ", ".join(map(str, sorted(some)))) for word, some in (
            ("begun", now.keys() - was.keys()), ("ended", was.keys() - now.keys())) if some]
        if words:
            self.log("t%d scripts %s" % (tick, " ".join(words)))

    # ---- one goal

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        """Advance the current goal by one sample on levels eight through fifteen.
        On foot, the driver checks for a fight or a low shield first. For take, fly and land,
        later_air calls this method before those checks if the unit is in the pilot's seat."""
        if str(goal).startswith("over"):
            self.level_over(seconds, tick, goal)
        elif goal == SHIP_GOAL and (device_value(reads, SHIP) or 0.0) > 0.5:
            self.board_again(tick)
        elif self.carried_up(seconds, tick, pos):
            pass
        elif isinstance(goal, int):
            self.to_volume(seconds, tick, reads, pos, fw, goal)
        else:
            self.one_step(seconds, tick, reads, pos, fw, goal)

    def level_over(self, seconds, tick, goal):
        """The level's own last script has what it waits for."""
        if self.s.get("later_over") != goal:
            self.s["later_over"] = goal
            self.send(LET_GO)
            self.log(
                "%.1f s t%d: the level's own last script has what it waits for: its scene is watched, nothing pressed" %
                (seconds, tick))

    def board_again(self, tick):
        """The ship is still near where the unit boarded it: back to the goal of its control."""
        s = self.s
        s["passed"].pop()
        s["goal"] -= 1
        s.setdefault("later_step", {}).pop(self.goal, None)
        self.log("t%d the ship is still where it was boarded: its control again" % tick)

    def scene_plays(self, reads):
        """Whether a scene of the level's own plays."""
        v = reads.get(watches.SCENE)
        return isinstance(v, int) and bool(v >> 8 & 0xff)

    def to_volume(self, seconds, tick, reads, pos, fw, goal):
        """Walk to the goal's volume and stay inside for INSIDE ticks.
        A volume immediately before the end goal and those marked "at once" count on entry.
        While a scene plays, the scene itself completes a volume immediately before the end goal. For other volumes,
        stop any active route and wait. Outside a scene, an unread volume counts as passed."""
        s, level = self.s, self.later_level()
        last, at_once, number = goal == level["goals"][-2], goal in level.get("at once", ()), volume_number(goal)
        volume = box(reads, number)
        if at_once and self.taken_away(seconds, tick, pos, goal, volume):
            return
        if self.scene_plays(reads):
            # (nothing is pressed in a scene: a jump at what seems to hold the unit there skips it)
            if last:
                self.passed(seconds, tick, pos, "its scene plays")
            elif s.get("later_way"):
                self.later_stop()
                s.pop("later_way", None)
        elif volume is None:
            self.passed(seconds, tick, pos, "volume not read")
        elif not inside(pos, volume):
            s["inside_since"] = None
            self.later_go(seconds, tick, reads, pos, fw, goal, {"volume": number})
        elif not unit_inside(pos, volume):
            # (it stands on something just under the volume's top: down from that, and on)
            s["inside_since"] = None
            self.step_to(pos, fw, center(volume), VOLUME_STEP_TICKS, tick)
        else:
            if s.get("inside_since") is None or s["inside_since"] > tick:
                s["inside_since"] = tick
                self.log("%.1f s t%d: inside volume %s at %s" % (seconds, tick, goal, self.where(pos)))
                self.later_stop()
            long = tick - s["inside_since"]
            if long >= INSIDE or last or at_once:
                s.pop("later_way", None)
                self.passed(seconds, tick, pos, "inside %d ticks" % long)

    def taken_away(self, seconds, tick, pos, goal, volume):
        """Whether the volume's scene has put the unit elsewhere before a sample has seen it inside. True when the
        goal is passed by that."""
        was_goal, was_tick, was_at = self.s.get("at_once") or (None, tick, pos)
        self.s["at_once"] = goal, tick, pos
        if was_goal != goal or not 0 < tick - was_tick < 90 or math.dist(was_at, pos) <= 6.0 or not volume or \
                flat(was_at, center(volume)) >= max(volume.extent[:2]):
            return False
        self.passed(seconds, tick, pos, "its scene has put the unit %.0f away" % math.dist(was_at, pos))
        return True

    # ---- the steps of a wait

    def step_now(self, goal, tick):
        """The step a wait is at, as (its index, since when): the first, since now, where the goal has none yet. A wait
        begins again if its step is past the end of its list after the files are loaded again. A set back begins them all
        again (set_backs.LATER_MARKS)."""
        at = self.s.setdefault("later_step", {})
        n, since = at.get(goal, (0, tick + 1))
        if since > tick or n >= len(self.later_level()["waits"][goal]):
            at[goal] = (0, tick)
        return at[goal]

    def one_step(self, seconds, tick, reads, pos, fw, goal):
        """Check whether the current step ends before performing its action.
        If a condition ends the step, leave the next action for another sample.
        Otherwise carry out the action named by the step."""
        s, level, (n, since) = self.s, self.later_level(), self.step_now(goal, tick)
        steps = level["waits"][goal]
        what, about, front, edge, conditions = step_parts(steps[n])
        if what in EXACT:
            s["needs_room"] = tick          # (a second player keeps off meanwhile)
        self.note_height(tick, pos)
        if self.step_ends(seconds, tick, pos, goal, conditions, At(tick, reads, pos, since)):
            return
        if what == "use":
            # (a control with a known front, right after a fall or another use, rides on the lift plate under the unit)
            on_plate = bool(front and n and steps[n - 1][0] in ("fall", "use"))
            self.use_control(seconds, tick, reads, pos, fw, StepKey(goal, n), about, front, on_plate)
        elif what == "fall":
            self.fall_in(seconds, tick, reads, pos, fw, StepKey(goal, n), about)
        elif what == "leap":
            self.leap(tick, pos, fw, about, front)
        elif what == "spring":
            self.later_spring(seconds, tick, reads, pos, fw, goal, about, front, edge)
        elif what == "stand":
            self.stand_near(seconds, tick, reads, pos, fw, StepKey(goal, n), about)
        elif what == "keep":
            self.keep_to(seconds, tick, reads, pos, fw, goal, about)
        elif what == "board":
            self.later_board(seconds, tick, reads, pos, fw, about)
        elif what == "aboard":
            self.keep_aboard(tick, reads, pos, fw, *about)
        elif what == "take":
            self.later_take(seconds, tick, reads, pos, fw, goal, about)
        elif what in ("fly", "land"):
            if s.get("seat"):
                self.later_fly(seconds, tick, pos, about, what == "land")
        elif what == "hold":
            self.hold_still(tick, pos, fw)
        elif not self.later_hunt(seconds, tick, reads, pos, fw):
            self.later_stop()

    def step_ends(self, seconds, tick, pos, goal, conditions, at):
        """Whether one of the step's conditions holds: on to the next step, to the first one again, or past the goal."""
        s, steps = self.s, self.later_level()["waits"][goal]
        n, _ = s["later_step"][goal]
        for condition in conditions:
            why = self.holds(condition, at)
            if why:
                name = condition[0]
                break
        else:
            return False
        self.log("%.1f s t%d: %s, step %d: %s" % (seconds, tick, goal, n + 1, why))
        self.later_stop()
        s.pop("later_way", None)
        if name == "afoot":
            s["other_car"] = None           # (forget the wingman's vehicle when the first player counts as on foot)
        if name in BEGINS_ANEW:
            s["later_step"][goal] = (0, tick)
        elif n + 1 < len(steps):
            s["later_step"][goal] = (n + 1, tick)
        else:
            s["later_step"].pop(goal)
            # (the last step of a later.plug: its piston can bring the unit up again, see carried_up)
            if steps[n][0] == "fall" and name == "below" and conditions[-1][0] == "again":
                s["later_shaft"] = (goal, steps[n][1], tick)
            self.passed(seconds, tick, pos, why)
        return True

    def carried_up(self, seconds, tick, pos):
        """Return True if the driver rolls back to the last shaft goal to try the descent again.
        The unit can land on the piston 2.4 below the rim as the piston starts back up. The floor is at
        least 3.4 below the rim. Retry when the unit is back near the rim and its height is steady."""
        s, shaft = self.s, self.s.get("later_shaft")
        if shaft is None:
            return False
        goal, hole, since = shaft
        passed = [g for g, _ in s["passed"]]
        if not 0 <= tick - since < 1800 or pos[2] < hole[2] - 3.2 or goal not in passed:
            s.pop("later_shaft")
            return False
        was, s["later_shaft_z"] = s.get("later_shaft_z"), pos[2]
        if pos[2] < hole[2] - 1.0 or flat(pos, hole) > 8.0 or was is None or abs(pos[2] - was) > 0.02:
            return False
        self.log("%.1f s t%d: the piston has carried the unit up again, to %s: back to %s from goal %s" % (
            seconds, tick, self.where(pos), goal, self.goal))
        self.later_stop()
        self.forget(("later_shaft", "later_shaft_z", "later_way", "later_fall"))
        s.get("later_step", {}).pop(goal, None)
        s["goal"] = passed.index(goal)
        s["passed"] = s["passed"][:s["goal"]]
        self.reset_walk()
        return True

    def later_boarding(self):
        """Whether the goal's present step is one that wants the unit on somebody else's car, or
        the level is at its end."""
        return str(self.goal).startswith("over") or self.step_name() == "board"

    def step_name(self):
        """Return the action of the step that the goal's wait is at ("use", "board" and so on), or None where the goal
        has no wait."""
        goal, level = self.goal, self.later_level()
        steps = level["waits"].get(goal) if level and isinstance(goal, str) else None
        n, _ = self.s.get("later_step", {}).get(goal, (0, 0))
        return steps[n][0] if steps else None
