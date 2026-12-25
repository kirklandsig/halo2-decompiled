"""Runs: stretches of the way that are gone through without a fight and without a way back, for
either would be worse."""

from driver import levels
from driver.geometry import centre, flat, local
from driver.levels import level3

RUN_FOR, RUN_FOR_FAR = 900, 1800            # ticks of a run at the most, and of one on a way where nobody turns back
RUN_AGAIN = 100                             # ticks from the end of one to the next


class Runs:
    """s["rush"] is the tick the run under way began at (or its last goal was passed), s["rush_for"] the ticks of one
    that has no goal of its own."""

    def rush(self, seconds, tick, pos, goal, volume):
        """Whether the unit runs: on the last stretch to a goal of RUSH, or for one of the reasons below."""
        s = self.s
        for k in ("rush", "rushed"):
            if s.get(k, 0) > tick:
                s.pop(k)                    # (of a later game time, the level set back since)
        if self.off_slope_platform(seconds, tick, pos, goal) or "rush" not in s and (
                self.past_strong_ones(seconds, tick, pos, goal) or self.turned_back_often(seconds, tick, pos, goal)):
            return True
        there = self.on_last_stretch(pos, goal, volume)
        if "rush" in s:
            most = s.get("rush_for", 0) if not there else RUN_FOR_FAR if goal in levels.NO_BACK else RUN_FOR
            if (there or "rush_for" in s) and tick - s["rush"] <= most:
                return True
            self.log("t%d the run is over after %d ticks, at %s" % (tick, tick - s["rush"], self.where(pos)))
            s["rushed"] = tick
            s.pop("rush")
            s.pop("rush_for", None)
            return False
        shield, needed = (s.get("vit_now") or (0, 0, 0, 0))[3], \
                0.0 if goal in levels.NO_BACK else 0.95 if s.get("retreat") else 0.6
        if not there or tick - s.get("rushed", -10000) < RUN_AGAIN or shield < needed:
            return False
        # (a weapon first; and rounds are saved but before the last volume, which has nothing behind it)
        if self.o["take"] and (s.get("take") or self.calm(tick) and self.short() and self.arms(tick, pos, True)) or \
                goal in levels.RUSH_DRY and goal != 1065 and not self.dry():
            return False
        self.run_for(seconds, tick, pos, "%.1f from volume %s" % (flat(pos, centre(volume)), goal))
        return True

    def on_last_stretch(self, pos, goal, volume):
        """Whether the goal is one of RUSH and as near as that says; a run that is on lasts to 3 farther off, and
        through a sample without the volume."""
        runs = "rush" in self.s
        if goal not in levels.RUSH or volume is None:
            return goal in levels.RUSH and runs
        reach, height = levels.RUSH[goal], local(pos, volume)[2]
        below, above = (5.0, 6.0) if reach >= 60.0 else (1.5, 1.5)
        return flat(pos, centre(volume)) < reach + (3.0 if runs else 0.0) and -below <= height <= volume[4][2] + above

    def off_slope_platform(self, seconds, tick, pos, goal):
        """Off the third level's platform on the slope (PLATFORM), before it goes up again with the unit on it."""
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
        """Past those whom nothing from the front harms (ARMOURED), once none of them stands in the way."""
        s = self.s
        if goal not in levels.ARMOURED or "origin" not in s or s.get("take") or tick - s.get("rushed", -10000) < 60 or \
                (s.get("vit_now") or (0, 0, 0, 0))[3] < 0.7:
            return False
        hard = [a[3] for a in self.foes(pos, 9.0) if a[1] in levels.ARMOURED[goal]]
        left = [w for w in levels.WAYS.get(goal, ()) if w[0] > self.frame(pos)[0] + 1.0]
        if not hard or not left:
            return False
        to = self.unframe(left[0])
        far = max(flat(to, pos), 0.01)
        ux, uy = (to[0] - pos[0]) / far, (to[1] - pos[1]) / far
        if any(-0.3 < (x - pos[0]) * ux + (y - pos[1]) * uy < 5.0 and abs((x - pos[0]) * uy - (y - pos[1]) * ux) < 1.1
               for x, y, _ in hard):
            return False
        self.run_for(seconds, tick, pos, "%d of the gate's strong ones near and none in the way" % len(hard), 500)
        return True

    def turned_back_often(self, seconds, tick, pos, goal):
        """On where the unit was turned back three times on one of the last stretches that keep no weapon
        (TURNED_BACK)."""
        s = self.s
        if goal not in levels.TURNED_BACK or s.get("turned_back", {}).get(goal, 0) < 3 or \
                tick - s.get("rushed", -10000) < RUN_AGAIN or \
                (s.get("vit_now") or (0, 0, 0, 0))[3] < 0.6:
            return False
        s["turned_back"][goal] = 1
        self.run_for(seconds, tick, pos, "turned back three times before volume %d" % goal, RUN_FOR)
        return True

    def run_for(self, seconds, tick, pos, why, most=None):
        """A run along the way begins: the fight and the retreat are over. One from a retreat, or one for so many ticks,
        takes the way up at its nearest place."""
        s = self.s
        anew = most or s.get("retreat")
        s["rush"] = tick
        s.pop("rush_for", None)
        if most:
            s["rush_for"] = most
        self.fight_end(tick, "a run")
        for k in ("pending", "climb", "retreat", "retreat_stood", "retreat_from", "retreat_back", "retreat_path",
                  "return", "return_last", "return_stuck", "return_from") + (("hint_i", "hint_line") if anew else ()):
            s.pop(k, None)
        self.log("%.1f s t%d: %s at %s: a run for it, no fight and no way back" % (seconds, tick, why, self.where(pos)))
