"""Choose what the driver does at each sample and when it advances to the next goal.
Start with Goals.play and Goals.act for the order of actions. Goals.passed records a completed goal and starts the next."""
import math

from driver import levels, look
from driver.geometry import box, centre, flat, half_turn, inside, local
from driver.levels import level3, level4
from driver.look import Look, floats
from driver.runs import RUN_STATE

# the first tick the driver walks at where the script takes no steps of its own at a level's start
START_TICK = 200
RUN_ON = 30                 # ticks after the script's own steps before the driver takes over
MENU_UP = 15.0              # seconds the pause screen has to bring the level back to its checkpoint


class Goals:
    """The play of the third to the seventh level (and, up to later_walk, of the ones after). A level's goals are passed
    in their order, each by its own sign: a stand in a volume, or a state of a script or a device."""

    def play(self, seconds, tick, reads, scripts, pos, fw):
        """One sample of the play: what is seen and felt is taken note of, then act decides."""
        s = self.s
        if pos is None or fw is None or not self.has_frame(seconds, tick, pos, fw):
            return
        self.look_round(seconds, tick, reads, scripts, pos)
        self.on_moving_ground(seconds, tick, reads, pos)
        self.kills(tick, reads)
        if "going_back" not in s:
            self.pace(seconds, tick, pos, fw)
        self.read_view(seconds, reads)
        if self.look is None:
            return                          # (without its rule the view cannot be turned)
        if tick < s["max_tick"] - 50:
            self.set_back(seconds, tick, pos)
            return
        s["max_tick"] = max(s["max_tick"], tick)
        if self.waits_for_set_back(seconds, tick) or s.get("fixed") is None and tick < START_TICK:
            return
        passive = self.only_counts(seconds, tick, pos)
        goal = self.goal
        volume = box(reads, levels.volume_number(goal)) if isinstance(goal, int) else None
        self.actors(tick, reads, pos, fw)
        if passive:
            self.count_goal(seconds, tick, reads, pos, goal, volume)
            return
        self.act(seconds, tick, reads, pos, fw, goal, volume)
        if "going_back" in s:
            return
        self.stand_up(tick)
        # (last, whatever took the sample: this short press of the action button would end a long one at a control)
        self.load_in_a_lull(tick, reads, pos)

    def act(self, seconds, tick, reads, pos, fw, goal, volume):
        """What the sample is used for: the first thing on this list that has a use for it takes it, and the walk to the
        goal gets what is left."""
        s = self.s
        if (self.passed_by_script(seconds, tick, pos, goal)
                or self.save_asked_for(seconds, tick, pos, goal)
                or self.shut_in(seconds, tick, pos, goal)
                or self.off_foot(seconds, tick, reads, pos, fw)
                or self.in_a_jump(tick)
                or self.on_top_floor(seconds, tick, reads, pos, fw, goal)
                or self.off_the_lip(tick, pos, fw, goal)
                or not s.get("restored") and self.board(tick, reads, pos, fw)
                or self.cover_first(tick, pos, fw)
                or self.in_danger(seconds, tick, pos, fw, goal, volume)
                or self.restored(seconds, tick, pos)
                or self.waits_for_others(seconds, tick, reads, pos, fw)
                or self.save_by_goal(seconds, tick, reads, pos, goal)):
            return
        if s.get("later"):
            self.later_walk(seconds, tick, reads, pos, fw, goal)
        elif s["goal"] == len(self.goals) - 1:
            return                          # (the level's end: drive.py's sample goes on from there)
        elif not (self.level_goal(seconds, tick, reads, pos, fw, goal)
                  or self.fetch(tick, reads, pos)
                  or self.head_of_stair(tick, pos, fw, goal)
                  or self.waits_for_door(seconds, tick, pos, fw, goal)):
            self.walk_to_volume(seconds, tick, pos, fw, goal, volume)

    # ---- before the goal

    def has_frame(self, seconds, tick, pos, fw):
        """Whether the start's frame is taken, in which the third level's places are written (s["origin"],
        s["start_facing"]). At the opening, take the unit's place 1.5 s into play and check its facing at tick 15
        or later. When play resumes from a save, the frame already comes from two volumes."""
        s = self.s
        if "origin" not in s:
            if seconds < s["play"] + 1.5:
                return False
            s["origin"], s["start_facing"] = pos, math.atan2(fw[1], fw[0])
            self.log("%.1f s tick %d: the start's frame taken (world %.2f %.2f %.2f, facing %.1f degrees)" % (
                seconds, tick, pos[0], pos[1], pos[2], math.degrees(s["start_facing"])))
        if not s.get("start_facing_settled") and tick >= 15:
            s["start_facing_settled"] = True
            facing = math.atan2(fw[1], fw[0])
            if abs(facing - s["start_facing"]) > 0.02:
                self.log("t%d the start's facing settled at %.1f degrees (taken at %.1f): the frame turned" % (
                    tick, math.degrees(facing), math.degrees(s["start_facing"])))
                s["start_facing"] = facing
        return True

    def on_moving_ground(self, seconds, tick, reads, pos):
        """Update the platform and boarding state on level five or the lift and floor state on level seven."""
        if self.level == 5:
            self.platform(tick, reads, pos)
            self.deck(seconds, tick, pos)
        elif self.level == 7:
            self.plate(tick, pos)

    def read_view(self, seconds, reads):
        """The game's rule for the look stick as it is now, how long each axis has been held, and the view as
        (degrees round, degrees up)."""
        s, view = self.s, floats(reads.get(look.VIEW), 2)
        self.look, self.now = Look.read(reads) or self.look, seconds
        self.look_held = floats(reads.get(look.HELD), 2) or (0.0, 0.0)
        s["view"] = view and tuple(half_turn(math.degrees(v)) for v in view)

    def waits_for_set_back(self, seconds, tick):
        """Return True while the driver waits for a requested checkpoint restore.
        Hold back commands because the pause screen would take the button presses.
        If the restore has not happened after MENU_UP seconds, clear the request and resume play."""
        s = self.s
        if "going_back" not in s:
            return False
        if seconds - s["going_back"] < MENU_UP:
            return True
        s.pop("going_back")
        self.log("%.1f s t%d: not set back in 15 s: the walk goes on" % (seconds, tick))
        return False

    def only_counts(self, seconds, tick, pos):
        """Whether the followed script's own steps for the third level still run or ended less than RUN_ON ticks
        ago. Until then the driver counts the goals they pass and skips act. It can still turn away from a slow view."""
        s = self.s
        passive = s.get("fixed") is not None and tick + s.get("lost", 0) < s["fixed"] + RUN_ON
        if passive != s.get("was_passive"):
            s["was_passive"] = passive
            self.log("%.1f s t%d: the driver %s at %s" % (
                seconds, tick, "only counts the waits (the script's own steps run)" if passive else "walks from here",
                self.where(pos)))
        if passive and tick - s.get("traced", -1000) >= 50:
            s["traced"] = tick
            self.log("t%d at %s" % (tick, self.where(pos)))
        return passive

    def off_foot(self, seconds, tick, reads, pos, fw):
        """Try flying, leaving an unwanted seat or driving, in that order.
        Return a true value if one of these actions takes this sample."""
        s = self.s
        return (self.level in (6, 7) and self.fly(seconds, tick, pos)
                or s.get("later") and self.later_air(seconds, tick, reads, pos, fw)
                or (s.get("seat") or s.get("unseat")) and self.unwanted(tick, reads, pos)
                or (s.get("ride") or s.get("seat")) and self.ride(seconds, tick, reads, pos))

    def in_a_jump(self, tick):
        """Allow a pending push marked "up" or "jump" to end. A fight or a retreat would drop the steps still to come,
        the crouch in the air among them."""
        jump = self.s.get("pending") or {}
        return (jump.get("up") or jump.get("jump")) and \
                jump["t0"] <= tick < jump["t0"] + max(jump["n"] + 5, 50 if jump.get("up") else 0)

    def in_danger(self, seconds, tick, pos, fw, goal, volume):
        """Decide whether danger interrupts the walk to the goal. Return True if another action takes
        this sample. A run suppresses fighting and the usual shield check. It can still take the unit to nearby
        cover and back before the walk to the goal continues."""
        s, foes = self.s, self.foes()
        hit = tick - s.get("hit_at", -10000) <= 100
        runs = self.rush(seconds, tick, pos, goal, volume) or self.refuge(seconds, tick, pos) or self.lure(tick, pos)
        if runs and s.get("vitality"):
            self.record_trail(pos, s["vitality"].shield)        # (the way back from where the run ends)
        # (from such a rest first out again by the way it came in)
        if runs and "rush" in s and (self.rests_on_run(seconds, tick, pos, fw) or self.returning(tick, pos, fw)):
            return True
        # After a recent hit during a retreat, give the fight first turn if an enemy is within 1.5.
        # If a fight is already active, use step_away instead.
        side = self.o["step_away"] if (s.get("fight") or {}).get("on") else 1.5
        if not runs and s.get("retreat") is not None and hit and any(math.dist(a.place, pos) <= side for a in foes) and \
                self.fight(seconds, tick, pos, fw, True):
            return True
        if not runs and not self.nearly_inside(pos, goal, volume, foes) and self.shield(seconds, tick, pos, fw):
            # (standing at the retreat's end and still hit there: the fight from there)
            if not (s.get("retreat_stood") == tick and hit and self.fight(seconds, tick, pos, fw, True)):
                self.fight_end(tick, "the shield is low")
            return True
        runs = runs or "rush" in s          # (begun just now, from a retreat's end)
        return not runs and (self.fight(seconds, tick, pos, fw) or self.take(tick, pos, fw) or
                             self.returning(tick, pos, fw))

    def nearly_inside(self, pos, goal, volume, foes):
        """Whether the unit is so near the goal's volume that it goes on in, whatever its shield: within 2.5 of the
        middle and at the volume's height. Not at volume 17 while an enemy within 7.0 sees it."""
        if volume is None or flat(pos, centre(volume)) >= 2.5 or \
                not -1.0 <= local(pos, volume)[2] <= volume.extent[2] + 1.0:
            return False
        return goal != 17 or not any(self.sees(a) and math.dist(a.place, pos) <= 7.0 for a in foes)

    def waits_for_others(self, seconds, tick, reads, pos, fw):
        """Stand in a volume whose script waits for all players, until they have stayed in it long enough or the wait
        runs out. Return True while the unit stands there."""
        if not self.waits_in_shared_volume(seconds, tick, reads, pos):
            return False
        if self.s.get("later"):
            self.later_stop()
        else:
            self.rest(fw, tick)
        return True

    # ---- the goal

    def level_goal(self, seconds, tick, reads, pos, fw, goal):
        """What only one level asks for, by that level's own file: True when the goal is no walk
        into a volume, or not yet."""
        return {3: self.goal3, 4: self.goal4, 5: self.goal5, 6: self.goal6,
                7: self.goal7}[self.level](seconds, tick, reads, pos, fw, goal)

    def waits_for_door(self, seconds, tick, pos, fw, goal):
        """Handle the wait for a door that a script unlocks late.
        Return True when the unit hunts, takes cover or waits in place.
        Return False when the caller can walk, even if the door is still closed and the unit
        can only go as far as the approach to it.
        The door before volume 21 opens once a group is beaten down. There the unit hunts: enemies within 20 in the
        first 1,200 ticks after the last goal, then within 40."""
        s, why = self.s, self.hold(goal, tick)
        if why and (goal == 21 and self.hunt(seconds, tick, pos, fw, 20.0 if tick - self.passed_at() < 1200 else 40.0)
                    or self.shelter(goal, tick, pos, fw)):
            return True
        if why and self.walks_to_door(goal, pos):
            if s.get("hold_walks") != goal:
                s["hold_walks"] = goal
                self.log("t%d %s: the walk to before the door meanwhile, from %s" % (tick, why, self.where(pos)))
            return False
        if why != s.get("hold_said"):
            s["hold_said"] = why
            self.log("%.1f s t%d: %s at %s" % (
                seconds, tick, "standing before volume %s: %s" % (goal, why)
                if why else "the wait before volume %s is over" % goal, self.where(pos)))
            if why:
                self.send(["+0 stick left 0 0"])
                s.pop("pending", None)
        if why:
            self.rest(fw, tick)
        return bool(why)

    def hold(self, goal, tick):
        """What the walk at a volume behind a door waits for, or None to walk. A level's doors are told by goal in its
        own file (DOORS). Each gives (whether it is open, or None where that is not read; the ticks it is waited for at
        the most, or None for no end; the words for the log; the ticks to which they round the wait down)."""
        s, door = self.s, levels.DOORS.get(goal)
        since = tick - self.passed_at(tick)
        if door is None or s.get("hold_open") == goal:
            return None
        is_open, most, words, step = door(self)
        if is_open is None:
            return None
        if is_open or most is not None and since >= most:
            s["hold_open"] = goal
            return None
        return words % ((since - since % step,) if most is None else (since - since % step, most))

    def walks_to_door(self, goal, pos):
        """Whether the walk goes on during the third level's waits, along the known way as far as before the door."""
        s, way = self.s, self.ways.get(goal)
        if goal not in (2, 21) or not way or not self.o["hints"] or s.get("known_over"):
            return False
        if goal == 21:
            return "search" not in s and s.get("known_point", 0) < len(way) - 1
        # (to the foot of the ramp before it)
        return s.get("search", {}).get("goal") != goal and self.frame(pos)[2] > -5.7

    def walk_to_volume(self, seconds, tick, pos, fw, goal, volume):
        """The walk into a volume, and the stand in it until its wait counts as passed."""
        s = self.s
        if "search" in s and s["search"].get("goal") != goal:
            self.reset_walk()               # (a search made for something else on the way)
            self.log("t%d the goal is now volume %s: the walk begins again at %s" % (tick, goal, self.where(pos)))
        way = (goal, tuple(self.ways.get(goal) or ()))
        if s.get("walk_way") != way:
            if s.get("walk_way") is not None or "search" in s or "known_point" in s:
                self.reset_walk()           # (the driver's files were changed in a run that goes on)
                self.log("t%d the known way to volume %s is new: the walk begins again at %s" % (
                    tick, goal, self.where(pos)))
            s["walk_way"] = way
        if goal == 13 and self.stand13(seconds, tick, pos, fw) or self.quiet(pos, fw, tick) or volume is None:
            return
        if self.approach(goal, volume, pos, fw, tick, seconds):
            self.stands_inside(seconds, tick, pos, goal)

    def count_goal(self, seconds, tick, reads, pos, goal, volume):
        """Track progress toward the goal while the script controls the unit.
        Check the device goal or record how long the unit stays inside the goal's volume."""
        s = self.s
        if goal == "device":
            self.device_goal(seconds, tick, reads, pos)
        elif volume is not None and inside(pos, volume):
            if s.get("inside_since") is None:
                s["inside_since"] = tick
                self.log("%.1f s t%d: inside volume %s at %s (the script's own steps)" % (
                    seconds, tick, goal, self.where(pos)))
            self.stands_inside(seconds, tick, pos, goal)
        else:
            if s.get("inside_since") is not None:
                self.log("t%d: out of volume %s again at %s" % (tick, goal, self.where(pos)))
            s["inside_since"] = None

    def stands_inside(self, seconds, tick, pos, goal):
        """The unit is in the goal's volume: passed after the level's DWELL ticks, but for the third level's volumes
        with a sign of their own."""
        since = tick - self.s["inside_since"]
        passed = self.wait_is_over(goal, tick, since)
        if passed is None:
            passed = since >= levels.DWELL.get(goal, 100)
        if passed:
            self.passed(seconds, tick, pos, "inside %d ticks" % since)

    def passed_at(self, none=None):
        """Return the tick when the last goal passed. Before the first goal passes, return the
        caller's none argument, which defaults to None."""
        if not self.s.get("passed"):
            return none
        _, tick = self.s["passed"][-1]
        return tick

    def passed_by_script(self, seconds, tick, pos, goal):
        """Mark the goal passed and return True if a script, global or device shows the wait is over.
        The unit may have been driven out of the volume before the walk counted it.
        Return False if none of these readings establishes that the wait is over."""
        last = self.passed_at()
        since = None if last is None else tick - last
        why = self.script_is_past(goal, since)
        if not why and since is not None and since >= 30 and goal in level4.TOLD and \
                self.script_global(level4.TOLD[goal]):
            why = "global %d set: that section's script is past its wait" % level4.TOLD[goal]
        if why:
            self.passed(seconds, tick, pos, why)
        return bool(why)

    def passed(self, seconds, tick, pos, note):
        """The goal is done: on to the next one, with a walk that begins again. note tells the log how it was passed.
        A run through fire gets its whole time again. It ends instead before a goal of FIGHT_FOR, and one with a time
        of its own (rush_for) ends once the enemies of ARMOURED are behind the unit. Past a door that shuts behind the
        unit (DOOR_SHUTS) the trail back is forgotten."""
        s = self.s
        goal = self.goal
        s["passed"].append((goal, tick))
        s["goal"] += 1
        fought = s["goal"] < len(self.goals) and self.goal in levels.FIGHT_FOR
        behind = "rush_for" in s and goal in levels.ARMOURED and self.goal not in levels.ARMOURED
        if "rush" in s and (fought or behind):
            self.log("t%d the run is over: the way to volume %s is fought for" % (tick, self.goal) if fought else
                     "t%d the run is over: the strong ones are behind the unit" % tick)
            self.forget(RUN_STATE)
        elif "rush" in s:
            s["rush"] = tick                # (a run that is on has all its ticks for the next volume again)
        self.reset_walk()
        if goal in level3.DOOR_SHUTS:
            s.pop("trail", None)
            s.pop("trail_healed", None)
        self.log("%.1f s t%d: goal %s done (%s) at %s; next %s" % (seconds, tick, goal, note,
                                                                   self.where(pos), self.goal))
