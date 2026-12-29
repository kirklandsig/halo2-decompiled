"""Reset the driver's state after a checkpoint restore and decide when to resume walking."""
from driver import levels
from driver.geometry import bearing, half_turn
from driver.retreat import RETURN_STATE
from driver.runs import RUNS_WITH

EARLY_AFTER = 2             # consecutive short lives before the first early start
RETRY_INTERVAL = 4          # try the usual wait again on short lives 5, 9, 13, ...
QUICK = 400                 # fewer ticks lost on a repeat restore count as a short life
# Maximum wait for the shield and usual minimum wait from the second restore of a save onward, in ticks.
STAND_MOST, STAND_MORE = 600, 300
SHIELD_STEP = 0.02          # a shield lower by more than this share has fallen
SAME_SAVE = 60              # a save's restores begin within so many ticks of its first restore
# Discard actions and timestamps from the lost stretch of play when the game clock goes back.
# "Later" means after the tick gone back to, in any level. It does not mean the later levels.
LATER_MARKS = ("retreat", "trail", "trail_healed", "retreat_back", *RETURN_STATE,
               "hit_at", "actors_at", "fight", "turn", "moving_fire", "moving_at", "swapped", "threw", "aligning", "rushed",
               "rose", "low_at", "later_step", "stepped_at", "used_at", "leapt_at", "later_hop")


class SetBacks:
    """The driver after a life is lost."""

    def set_back(self, seconds, tick, pos):
        """The game time has gone back: the goals passed since then are asked for again."""
        s, lived = self.s, self.s["max_tick"] - tick
        before = len(s["passed"])
        s["passed"] = [(goal, at) for goal, at in s["passed"] if at <= tick]
        s["goal"] = len(s["passed"])
        self.log("%.1f s: set back, game time %d to %d; %d waits passed before, %d now; goal %s; at %s" % (
            seconds, s["max_tick"], tick, before, len(s["passed"]), self.goal, self.where(pos)))
        s["lost"], s["max_tick"] = s.get("lost", 0) + lived, tick
        s.pop("going_back", None)
        self.reset_walk()
        for k in LATER_MARKS:
            s.pop(k, None)
        self.send(["+0 stick left 0 0", "+0 stick right 0 0"])
        saves = s.setdefault("save_set_backs", {})           # (the set backs to each save, by its tick)
        save = min(saves, key=lambda k: abs(k - tick)) if saves else None
        if save is None or abs(save - tick) > SAME_SAVE:
            save = tick
        saves[save] = saves.get(save, 0) + 1
        s["restored"] = {"tick": tick, "n": saves[save]}
        s["quick"] = s.get("quick", 0) + 1 if lived < QUICK and saves[save] > 1 else 0

    def early(self):
        """Return True to skip the minimum wait and fight from farther away after repeated short lives.
        Start with the second consecutive short life. Try the usual rules again on the fifth, ninth
        and every fourth short life after that."""
        n = self.s.get("quick", 0)
        return n >= EARLY_AFTER and n % RETRY_INTERVAL != 1

    def restored(self, seconds, tick, pos):
        """Return True while waiting for the shield or turning toward the suspected attacker.
        Skip both on routes that avoid combat, and in a run with at least RUNS_WITH of the shield.
        Otherwise wait for a full shield up to STAND_MOST ticks.
        Repeat restores normally require at least STAND_MORE ticks and a turn toward the last hit.
        End the wait and cancel the turn if the shield drops below 0.7 and falls more than SHIELD_STEP
        from its highest reading during the wait."""
        s, r, fw = self.s, self.s.get("restored"), self.s.get("facing")
        if not r:
            return False
        if levels.DASH.get(self.goal, (0.0,))[0] < 0.0 or "rush" in s and self.shield_now() >= RUNS_WITH:
            s.pop("restored")
            return False
        vitality, since = s.get("vitality"), tick - r["tick"]
        stand = 0 if self.early() else STAND_MORE * min(1, r["n"] - 1)
        shield = vitality.shield if vitality else 1.0
        if vitality:
            r["best shield"] = max(r.get("best shield", 0.0), shield)
        falling = r.get("stood") and shield < min(0.7, r.get("best shield", 0.0) - SHIELD_STEP)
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
        if r["n"] >= 2 and s.get("hit_by") and r.get("turned", 0) < 8 and not falling and \
                self.turns_to_attacker(tick, pos, fw, r):
            return True
        s.pop("restored", None)
        if "rush" in s:
            s["rush"] = tick                # (a run's time begins with the walk)
        return False

    def turns_to_attacker(self, tick, pos, fw, r):
        """Turn the view to the side, to the place of the enemy that most likely fired the last hit (s["hit_by"]). Return True
        while the turn goes on, the wait for the view to come level or to end an earlier turn included, and False once the
        place is less than 12 degrees to a side of the view, however high it lies."""
        if not self.risen(fw, tick):
            return True
        yaw, pitch = self.view(fw)
        if self.view_turning(tick, yaw, pitch):
            return True
        by = self.s["hit_by"]
        off = half_turn(bearing(pos, by) - yaw)
        if abs(off) >= 12.0:
            r["turned"] = r.get("turned", 0) + 1
            self.turn_view(off, 0.0, tick, yaw, pitch)
            return True
        self.log("t%d the view at where the one stood that hit the unit, %s" % (tick, self.where(by)))
        return False
