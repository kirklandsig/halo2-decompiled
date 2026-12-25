"""When the level is set back to its last save, after the unit has fallen: what is forgotten, and the stand
before the unit goes on."""
from driver import levels
from driver.geometry import bearing, half_turn

QUICK = 400                 # a life this short, twice in a row from one save, counts as lost at once (early)
# ticks of the stand until the shield is full, at the most, and of the second one at the same save, at the least
STAND_MOST, STAND_MORE = 600, 300
SAME_SAVE = 60              # a save's restores begin within so many ticks of each other
# what holds by the later game time: left there, it would rule until the clock has caught up
LATER_MARKS = ("retreat", "trail", "trail_full", "retreat_back", "return", "return_last", "return_stuck", "return_from",
               "hit_at", "actors_at", "fight", "turn", "going", "moving_at", "swapped", "threw", "aligning", "rushed",
               "rose", "low_at")


class SetBacks:
    """The driver after a life is lost."""

    def set_back(self, seconds, tick, pos):
        """The game time has gone back: the goals passed since then are asked for again."""
        s, lived = self.s, self.s["max_tick"] - tick
        before = len(s["passed"])
        s["passed"] = [g for g in s["passed"] if g[1] <= tick]
        s["goal"] = len(s["passed"])
        self.log("%.1f s: set back, game time %d to %d; %d waits passed before, %d now; goal %s; at %s" % (
            seconds, s["max_tick"], tick, before, len(s["passed"]), self.goal, self.where(pos)))
        s["lost"], s["max_tick"] = s.get("lost", 0) + lived, tick
        s.pop("going_back", None)
        self.reset_walk()
        for k in LATER_MARKS:
            s.pop(k, None)
        self.send(["+0 stick left 0 0", "+0 stick right 0 0"])
        saves = s.setdefault("saves", {})           # (the set backs to each save, by its tick)
        save = min(saves, key=lambda k: abs(k - tick)) if saves else None
        if save is None or abs(save - tick) > SAME_SAVE:
            save = tick
        saves[save] = saves.get(save, 0) + 1
        s["restored"] = {"tick": tick, "n": saves[save]}
        s["quick"] = s.get("quick", 0) + 1 if lived < QUICK and saves[save] > 1 else 0

    def early(self):
        """Whether the last lives from one save were each lost at once: such a save is made in the enemies' sight, so
        the unit does not stand after a set back, and fights from farther off, before the first hit. Every fourth such
        life goes by the old rule."""
        n = self.s.get("quick", 0)
        return n >= 2 and n % 4 != 1

    def restored(self, seconds, tick, pos):
        """The stand after a set back, until the shield is full (STAND_MOST ticks at the most), and STAND_MORE ticks at
        the second set back to the same save, unless its shield falls while it stands; then the view turned at where
        the last hit came from. Not on a way where nobody is fought: the unit would be struck where it stands. True
        while it has the sample."""
        s, r, fw = self.s, self.s.get("restored"), self.s.get("fw_seen")
        if not r:
            return False
        if levels.DASH.get(self.goal, (0.0,))[0] < 0.0:
            s.pop("restored")
            return False
        vitality, since = s.get("vit_now"), tick - r["tick"]
        stand = 0 if self.early() else STAND_MORE * min(1, r["n"] - 1)
        shield = vitality[3] if vitality else 1.0
        falling = r.get("stood") and shield < 0.7
        if not falling and (since < stand or shield < 0.99 and since < max(stand, STAND_MOST)):
            if not r.get("stood"):
                r["stood"] = True
                self.log("%.1f s t%d: set back %d of this save: standing %d ticks, and until the shield (%.2f) is "
                         "full, at %s" % (
                    seconds, tick, r["n"], stand, shield, self.where(pos)))
            self.rest(fw, tick)
            return True
        if r.get("stood") and not r.get("said"):
            r["said"] = True
            self.log("%.1f s t%d: stood %d ticks after the set back, shield %.2f%s: the walk goes on" % (
                seconds, tick, since, shield, " and falling" if falling else ""))
        if r["n"] >= 2 and s.get("hit_by") and r.get("turned", 0) < 8 and not falling:
            if not self.risen(fw, tick):
                return True
            yaw, pitch = self.view(fw)
            if self.view_turning(tick, yaw, pitch):
                return True
            off = half_turn(bearing(pos, s["hit_by"]) - yaw)
            if abs(off) >= 12.0:
                r["turned"] = r.get("turned", 0) + 1
                self.turn_view(off, 0.0, tick, yaw, pitch)
                return True
            self.log("t%d the view at where the one stood that hit the unit, %s" % (tick, self.where(s["hit_by"])))
        s.pop("restored", None)
        return False
