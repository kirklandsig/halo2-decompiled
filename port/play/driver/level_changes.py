"""From one level to the next: when a level's play begins, and what is done between the end of one
and the start of another."""
from driver import levels
from driver.geometry import flat
from driver.levels import level3, level4, level5, level6, level7
from driver.levels.level4 import RESET_DROP

# seconds without a scene after the button that skips the third level's opening one: the play is on
SCENE_OVER = 4.0
LEVEL5_OPENING_END = 2400    # last tick that can still belong to the opening scene (Level5.opening5)
MIN_PREVIOUS_TICK, MAX_TICK_GAP = 200, 300  # exclusive bounds after a load
FIRST_SCENE, OPENING, CLOSING = "first level's scene", "third level's opening scene", "closing scene"
# what is kept as a new level begins: the run's own state, not the last level's. The exception is "l2", the second
# level's, which Level2.second_level looks at on every sample
KEPT = ("difficulty", "last_log", "newest_tick", "least_interval", "level_seen_at", "level_seen_tick", "no_level_looks",
        "l2", "pace_samples", "menus_done", "clock_offsets", "clock_offset", "made")
# what is forgotten as the third level's play begins: the walk, the search and the trail so far
# Starting level three clears the trail but leaves the route and climb keys that walk.WALK_STATE also resets.
FORGOTTEN_WALK = ("pending", "search", "inside_since", "straight_fail", "no_way_said", "trail", "trail_healed")


def ready_after_load(pos, prev_tick, tick):
    """Return True when the unit has a position and two tick readings show play advancing after a load.
    The earlier tick must exceed 200. The later tick must advance by fewer than 300 ticks."""
    return (pos is not None and prev_tick is not None and tick is not None
            and MIN_PREVIOUS_TICK < prev_tick < tick < prev_tick + MAX_TICK_GAP)


class LevelChanges:
    """The driver between levels."""

    def start_at_goal(self, seconds, tick, goals, index, frame):
        """Start play in the given coordinate frame and mark the goals before index as passed."""
        self.s.update(play=seconds, max_tick=tick, goal=index, passed=[(g, 0) for g in goals[:index]], fixed=None,
                      start_facing_settled=True, moved_once=True)
        self.s["origin"], self.s["start_facing"] = frame

    def begin_level(self, seconds, tick, pos, goal, why):
        """The play of the fourth to the seventh level, from goal on. Of the last level only KEPT is kept."""
        s = self.s
        number = next(n for n, level in levels.BY_NUMBER.items() if goal in level.GOALS)
        level = levels.BY_NUMBER[number]
        i = level.GOALS.index(goal)
        for k in [k for k in s if k not in KEPT]:
            del s[k]
        s["level"] = number
        self.start_at_goal(seconds, tick, level.GOALS, i, (level.START, 0.0))
        self.send(["+0 stick left 0 0", "+0 stick right 0 0"])
        self.log("%.1f s: the %s level's play begins (tick %d), %s, at goal %s; the unit at %s" % (
            seconds, level.NAME, tick, why, goal, self.where(pos)))

    def no_level(self, seconds, count):
        """No level with a play of its own is loaded (or its volumes are not read): the last one is over
        after three such samples, once the volume count is read."""
        s = self.s
        s["no_level_looks"] = s.get("no_level_looks", 0) + 1
        if s.get("level_seen_at") is not None and s["no_level_looks"] >= 3 and isinstance(count, int):
            self.log("%.1f s: the level is gone (volumes %s)" % (seconds, count))
            s["level_seen_at"] = None
            s.pop("play", None)

    def after_level(self, seconds, tick, count, pos):
        """One sample between a level's last goal and the next level's play, which begins once the opening scene of that
        one is over (opening4 to opening7 give the reason). With the skip option the A button is pressed through the
        closing scene, from 300 to 9,000 ticks after the last goal."""
        s, level = self.s, levels.BY_NUMBER[self.level]
        last, over = s.get("after"), self.passed_at()
        last_count, last_tick = last or (None, None)
        if last is None or last_count != count or None not in (tick, last_tick) and tick < last_tick - RESET_DROP:
            self.log("%.1f s: after the %s level: volumes %s, tick %s (%s before)%s" % (
                seconds, level.NAME, count, tick, "-" if last is None else "volumes %s, tick %s" % tuple(last),
                "; the unit at (world %.2f %.2f %.2f)" % pos if pos else ""))
        s["after"] = [count, tick if tick is not None else last_tick]
        begins = {3: self.opening4, 4: self.opening5, 5: self.opening6, 6: self.opening7}.get(self.level)
        why = begins(seconds, tick, count, pos, last) if begins else None
        if why:
            self.begin_level(seconds, tick, pos, levels.BY_NUMBER[self.level + 1].GOALS[0], why)
        elif self.o["skip"] and count == level.VOLUMES and None not in (tick, over) and \
                over + 300 <= tick < over + 9000:
            s["skipped"] = True
            self.press_through(seconds, tick, CLOSING)

    def press_through(self, seconds, tick, scene):
        """The A button through a scene that plays, every 150 ticks; told to the log where the scene has a name."""
        s = self.s
        if 0 <= tick - s.get("pressed_at", -10000) < 150:
            return
        if scene and s.get("pressed_for") != scene:
            self.log("%.1f s t%d: the %s: the A button, every 150 ticks" % (seconds, tick, scene))
        s["pressed_at"], s["pressed_for"] = tick, scene
        self.send(["+0 press a-button 4t"])

    def first_scenes(self, seconds, tick, count, pos):
        """The A button through the first level, which is one scene of 5,732 ticks, and through the third's opening
        scene, some 5,900 ticks long. Only with the menus by their screens, whose presses are over by then; a timed
        script has its own spare ones."""
        s = self.s
        if not (self.o["skip"] and self.o["menus"]) or pos is None or tick is None or tick < 60 or "play" in s or \
                not self.through_opening():
            return
        if count == 0 and s.get("menus_done"):
            self.press_through(seconds, tick, FIRST_SCENE)
        elif count == level3.VOLUMES and s.get("level_seen_at") is not None and seconds > s["level_seen_at"] + 2:
            self.press_through(seconds, tick, OPENING)

    def through_opening(self):
        """Whether play begins behind the third level's opening scene: after the levels before it, or by the level list."""
        return self.o["resume"] in (-1, level3.GOALS[0])

    def begin_after_scene(self, seconds, tick, prev_tick, count, reads):
        """The third level's play, once its opening scene is over: the tick goes back then. Skipped in its first ticks,
        the scene leaves a tick that has gone back by too little to tell. After the A button is pressed, play begins
        once at least three samples show no scene and SCENE_OVER seconds pass without one."""
        s = self.s
        if prev_tick is not None and tick < prev_tick - RESET_DROP and (s.get("level_seen_tick") or 0) > 1000:
            # (the new level's volumes were read while the tick was still the level before's: this drop is
            # the opening scene's start)
            self.log("%.1f s: the tick goes from %d to %d as the opening scene begins" % (seconds, prev_tick, tick))
            s["level_seen_tick"] = tick
            return
        if s.get("pressed_for") != OPENING or count != level3.VOLUMES or s.get("scene_seen") is None or \
                self.scene_plays(reads):
            s["scene_seen"], s["scene_looks"] = seconds, 0
        else:
            s["scene_looks"] += 1
        over = seconds - s["scene_seen"] >= SCENE_OVER and s["scene_looks"] >= 3
        if prev_tick is not None and (tick < prev_tick - RESET_DROP and seconds > s["level_seen_at"] + 1 or over):
            for k in FORGOTTEN_WALK + ("origin", "moved_once"):
                s.pop(k, None)
            s.update(play=seconds, max_tick=tick, goal=0, passed=[], fixed=level3.level5_ticks(self.script()))
            self.log("%.1f s: the play begins (tick %d, was %d)%s" % (
                seconds, tick, prev_tick,
                "" if s["fixed"] is None else "; the script's own steps take %d ticks" % s["fixed"]))

    def begin_from_save(self, seconds, tick, prev_tick, count, reads, pos):
        """Start play at the goal named by the resume option. For the first goal of level six or seven,
        use the same opening checks as after the previous level. For other goals, wait for the unit to
        appear and the ticks to advance from the saved game."""
        s, goal = self.s, self.o["resume"]
        for level, begins in ((level6, self.opening6), (level7, self.opening7)):
            if goal == level.GOALS[0]:
                if begins(seconds, tick, count, pos, None):
                    self.begin_level(seconds, tick, pos, goal, "from the level's start")
                return
        if not ready_after_load(pos, prev_tick, tick):
            return
        if goal == level5.GOALS[0] and tick <= LEVEL5_OPENING_END and \
                flat(pos, [a + b for a, b in zip(level4.START, level5.SCENE_PLACE)]) < 1.5:
            return                          # (the opening scene: its end would be taken for a set back)
        if any(goal in level.GOALS and count == level.VOLUMES for level in (level4, level5, level6, level7)):
            self.begin_level(seconds, tick, pos, goal, "from a kept save")
            return
        frame = level3.start_frame(reads)
        if frame is None or goal not in level3.GOALS:
            return
        i = level3.GOALS.index(goal)
        for k in FORGOTTEN_WALK:
            s.pop(k, None)
        self.start_at_goal(seconds, tick, level3.GOALS, i, frame)
        self.log("%.1f s: the play begins (tick %d) from a kept save, at goal %s; the start's frame from two boxes; "
                 "the unit at %s" % (
            seconds, tick, goal, self.where(pos)))
