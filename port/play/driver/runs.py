"""Decide when the unit should run past enemies and when to rest in nearby cover."""

from driver import levels
from driver.geometry import center, flat, local
from driver.levels import level3
from driver.retreat import RETURN_STATE, SHIELD_LOW

RUN_FOR, RUN_FOR_NO_BACK = 1200, 1800       # tick limits for ordinary goals and those in NO_BACK
RUNS_WITH = 0.6                             # the usual shield needed to begin a run on the last stretch
RUN_AGAIN = 100                             # ticks to wait before a last-stretch run or one after repeated retreats
RUN_STATE = ("rush", "rush_for", "rush_heals")
REST_NEAR = 7.0                             # a run low on shield rests in the goal's cover, if that is so near
STRONG_FOR = 900                            # tick limit for a run past enemies that attacks from the front cannot hurt (ARMORED)


class Runs:
    """Decides when the unit starts and ends a run past enemies and when to rest in cover.
    s["rush"] records the tick from which the run's time limit counts. Outside a goal's last stretch,
    s["rush_for"] gives the time limit in ticks for a timed run. A run out of a retreat that did not help
    ends sooner, once the shield is full again (s["rush_heals"])."""

    def rush(self, seconds, tick, pos, goal, volume):
        """Begin, continue or end a run past enemies. Return True while the unit runs.
        A run begins on the last stretch to a goal of RUSH, at the lower end of the sloping platform, past enemies of
        ARMORED, or with a retreat count of at least three at a goal of TURNED_BACK. One that another part
        began with run_for goes on here."""
        s = self.s
        for k in ("rush", "rushed"):
            if s.get(k, 0) > tick:
                s.pop(k)                    # (of a later game time, the level set back since)
        if self.off_slope_platform(seconds, tick, pos, goal) or "rush" not in s and (
                self.past_strong_ones(seconds, tick, pos, goal) or self.turned_back_often(seconds, tick, pos, goal)):
            return True
        if "rush" in s and s.get("retreat") is not None:
            s["rush"] = tick                # Reset the run's timer throughout the retreat, including the walk to cover.
            return False
        there = self.on_last_stretch(pos, goal, volume)
        if "rush" in s:
            most = s.get("rush_for", 0) if not there else RUN_FOR_NO_BACK if goal in levels.NO_BACK else RUN_FOR
            healed = "rush_heals" in s and self.healed()
            if not healed and (there or "rush_for" in s) and tick - s["rush"] <= most:
                return True
            self.log("t%d the run is over after %d ticks%s, at %s" % (
                tick, tick - s["rush"], ", the shield full again" if healed else "", self.where(pos)))
            s["rushed"] = tick
            self.forget(RUN_STATE)
            return False
        shield, needed = self.shield_now(), \
                0.0 if goal in levels.NO_BACK else 0.95 if s.get("retreat") else RUNS_WITH
        if not there or tick - s.get("rushed", -10000) < RUN_AGAIN or shield < needed:
            return False
        # Starting a run this way requires empty weapons at RUSH_DRY goals except level four's last volume.
        if self.weapon_first(tick, pos) or goal in levels.RUSH_DRY and goal != 1065 and not self.dry():
            return False
        self.run_for(seconds, tick, pos, "%.1f from volume %s" % (flat(pos, center(volume)), goal))
        return True

    def rests_on_run(self, seconds, tick, pos, fw):
        """On a run with the shield low, try the goal's cover if it is near. Return True when a retreat begins.
        The run's timer starts over during the retreat."""
        s, vitality = self.s, self.s.get("vitality")
        if not vitality or vitality.shield >= SHIELD_LOW or not s.get("trail"):
            return False
        way = self.cover(pos)
        return bool(way) and flat(pos, way[-1]) <= REST_NEAR and self.begin_retreat(seconds, tick, pos, fw, vitality)

    def on_last_stretch(self, pos, goal, volume):
        """Return True if the unit is within the goal's RUSH distance of the volume's middle, seen from above, and near
        its height. The height may be from 1.5 below the volume to 1.5 above it, or from 5 below to 6 above where the
        RUSH distance is 60 or more. An active run gets 3 extra units of horizontal range and can continue if the
        volume is unreadable."""
        runs = "rush" in self.s
        if goal not in levels.RUSH or volume is None:
            return goal in levels.RUSH and runs
        reach, height = levels.RUSH[goal], local(pos, volume)[2]
        below, above = (5.0, 6.0) if reach >= 60.0 else (1.5, 1.5)
        return flat(pos, center(volume)) < reach + (3.0 if runs else 0.0) and -below <= height <= volume.extent[2] + above

    def off_slope_platform(self, seconds, tick, pos, goal):
        """Start a run off the third level's sloping platform before it carries the unit back up.
        Return True when the unit has waited at the lower end for the time in PLATFORM and starts the run."""
        s = self.s
        if goal not in level3.PLATFORM or "origin" not in s:
            return False
        (x0, x1, y0, y1), high, most = level3.PLATFORM[goal]
        x, y, z = self.frame(pos)
        if not (x0 <= x <= x1 and y0 <= y <= y1 and z <= high):
            s.pop("low_at", None)
            return False
        if tick - s.setdefault("low_at", tick) < most or "rush" in s:
            return False
        s["low_at"] = tick
        self.run_for(seconds, tick, pos, "%d ticks on the platform at its lower end" % most, 200)
        return True

    def past_strong_ones(self, seconds, tick, pos, goal):
        """Start a timed run past nearby enemies that attacks from the front cannot hurt (ARMORED).
        Return True when the run starts. Wait until none of them blocks the path toward the next
        known waypoint ahead of the unit."""
        s = self.s
        if goal not in levels.ARMORED or "origin" not in s or s.get("take") or tick - s.get("rushed", -10000) < 60 or \
                self.shield_now() < 0.7:
            return False
        hard = [a.place for a in self.foes(pos, 9.0) if a.squad in levels.ARMORED[goal]]
        left = [w for w in levels.WAYS.get(goal, ()) if w[0] > self.frame(pos)[0] + 1.0]
        if not hard or not left:
            return False
        to = self.unframe(left[0])
        far = max(flat(to, pos), 0.01)
        ux, uy = (to[0] - pos[0]) / far, (to[1] - pos[1]) / far
        # Check each enemy's distance along the route and its distance to either side.
        if any(-0.3 < (x - pos[0]) * ux + (y - pos[1]) * uy < 5.0 and
               abs((x - pos[0]) * uy - (y - pos[1]) * ux) < 1.1
               for x, y, _ in hard):
            return False
        self.run_for(seconds, tick, pos, "%d of the gate's strong ones near and none in the way" % len(hard), STRONG_FOR)
        return True

    def turned_back_often(self, seconds, tick, pos, goal):
        """Start a run at a TURNED_BACK goal after three retreats, even with ammunition left. Return True when it starts.
        The shield must be at least 0.95. A weapon trip takes priority if weapon_first says so. The rounds in hand
        must not burst. The count then goes back to one, so two more retreats allow the next run."""
        s = self.s
        if goal not in levels.TURNED_BACK or s.get("turned_back", {}).get(goal, 0) < 3 or \
                tick - s.get("rushed", -10000) < RUN_AGAIN or not self.healed() or \
                self.weapon_first(tick, pos) or self.holds_blast():
            return False
        s["turned_back"][goal] = 1
        self.run_for(seconds, tick, pos, "turned back three times before volume %d" % goal, RUN_FOR)
        return True

    def weapon_first(self, tick, pos):
        """Whether a trip to a weapon comes before a run: one that is on, or one to a weapon that the level keeps near."""
        return bool(self.o["take"] and (self.s.get("take") or self.calm(tick) and self.short() and
                                        self.arms(tick, pos, True)))

    def run_for(self, seconds, tick, pos, why, most=None, until_healed=False):
        """End any fight or retreat and start a run. For a timed run (most ticks) or a run out of retreat,
        let the walk choose the nearest waypoint again."""
        s = self.s
        again = most or s.get("retreat")
        self.forget(RUN_STATE)
        s["rush"] = tick
        if most:
            s["rush_for"] = most
        if until_healed:
            s["rush_heals"] = True
        self.fight_end(tick, "a run")
        clear = ("pending", "climb", "retreat", "retreat_stood", "retreat_from", "retreat_back",
                 "retreat_path") + RETURN_STATE
        if again:
            clear += ("known_point", "known_line")
        for k in clear:
            s.pop(k, None)
        self.log("%.1f s t%d: %s at %s: a run for it, no fight and no way back" % (seconds, tick, why, self.where(pos)))
