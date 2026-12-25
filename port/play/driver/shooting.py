"""The hands in a fight: the trigger, blows, grenades and the change of weapon; and fire at an
enemy while the unit walks."""
import math

from driver import levels
from driver.fight import AMBUSH_REACH, FAR
from driver.geometry import bearing, flat, half_turn, heading
from driver.levels import level3
from driver.look import move_stick
from driver.weapons import OTHER_WEAPON

PULL, PULL_ON = 12, 5       # ticks from pull to pull of the trigger of a weapon that fires once a pull, and of each
# ticks the trigger is held on after a sample, and at a stretch: a weapon that charges fires as it is let go
HOLD, HOLD_MOST = 15, 45
BLOW_EVERY, THROW_EVERY = 25, 90
THROWS = 3                  # grenades in one fight
SWAP_AFTER = 12             # full bursts at one target before the other weapon
ALIGNED = 25                # ticks after a look at something in which the view is left alone


def due(f, name, tick, every):
    """Whether what f[name] says was done last is so many ticks past."""
    return tick - f.get(name, -1000) >= every


class Shooting:
    """What a sample of a fight sends. Lines are given with the ticks from now they are due at (send_timed)."""

    def aim_and_fire(self, f, tick, pos, yaw, pitch, d, a, seeing):
        """One sample of a fight with the enemy a, d away: the view, the hands and the feet."""
        s, pace = self.s, self.running_pace()
        for k in ("tilt", "turn"):
            s.pop(k, None)
        if self.stood(f, tick):
            return
        self.step_over(f, pos, tick)
        self.dodge(f, tick, pos, d, a)
        x, y, long, err = self.aim(f, a, pos, yaw, pitch)
        f["pushes"] += 1
        on, clear = self.on_target(f, a, pos, err), not self.in_line(a, d, pos)
        lines = self.hands(f, tick, pos, d, a, on, clear, int(math.ceil(long * pace)))
        lines += [(0, "stick right %.3f %.3f" % (x, y)), (long * pace, "stick right 0 0")]
        self.feet(f, tick, pos, yaw, d, a, clear, len(seeing))
        self.send_timed(lines + self.step_lines(f, tick, yaw), pace, f)
        self.tell_fight(f, tick, d, a, err)

    @staticmethod
    def on_target(f, a, pos, err):
        """Whether the view is on the enemy, so many degrees off its middle: a near one is wide."""
        far = max(flat(a[3], pos), 0.1)
        on = abs(err[0]) <= math.degrees(math.atan2(0.25, far)) + 1.5 and \
                abs(err[1]) <= math.degrees(math.atan2(0.3, far)) + 1.5
        f["aimed"] = f.get("aimed", 0) + (1 if on else 0)
        return on

    def in_line(self, a, d, pos):
        """Whether a friend stands nearer than the enemy a, within 10 degrees of the line to it."""
        way = bearing(pos, a[3])
        return any(not self.enemy(b[2]) and 0.3 < math.dist(b[3], pos) < d and
                   abs(half_turn(bearing(pos, b[3]) - way)) <= 10.0
                   for b in self.s.get("actors") or ())

    # ---- the hands

    def hands(self, f, tick, pos, d, a, on, clear, soon):
        """A blow at arm's length, the other weapon, a grenade, or the trigger: held while the view is on the target,
        and from the push's end on where it will be, soon ticks from now."""
        s, fire = self.s, None              # (the ticks from now the trigger is held from)
        bursts = s.get("blast") is not None and s["blast"] == s.get("weapon")
        no_shot = self.no_shot(f, pos, d, a, bursts)
        self.weigh_harm(f, a)
        if clear and on and d <= self.o["melee"] and due(f, "blow", tick, BLOW_EVERY):
            f["blow"], f["blows"] = tick, f["blows"] + 1
            lines = [(0, "press b-button 4t")]
        else:
            lines = []
            if clear and on and not no_shot:
                fire = 0
                self.count_burst(f, tick)
            elif clear and soon <= 8 and not no_shot and not bursts and d > self.o["melee"]:
                fire = soon
        now, other = s.get("rounds") or (None, None)
        press = self.other_weapon(f, tick) if fire == 0 or now == 0 and other or bursts and \
                s.get("on_deck") is not None else None
        press = press or clear and on and self.throw(f, tick, pos, d, a)
        if press:
            lines, fire = [(0, press)], None
        elif fire == 0 and s.get("trigger") and tick - f.get("down", tick) >= HOLD_MOST and not self.single():
            fire, f["down"] = None, tick + 1000         # (let go for one sample)
        if fire is not None:
            if not s.get("trigger") or f.get("down", tick) > tick:
                f["down"] = tick + fire
            return lines + self.trigger(f, tick, fire)
        return lines + self.let_go()

    def no_shot(self, f, pos, d, a, bursts):
        """Whether a shot would be lost or do the unit harm: a third burst at one that does not see the unit, a
        wall between them most often; and with a weapon whose rounds burst any at such a one, at arm's length, or
        between the platform's walls."""
        if bursts and (d < 2.0 or self.s.get("on_deck") is not None):
            return True
        return len(a) > 4 and a[4] in (0, -1) and (bursts or f.get("on_it", 0) >= 2 and
                                                   not (d <= AMBUSH_REACH and self.ambush(pos)))

    def weigh_harm(self, f, a):
        """Bursts that take of its body and shield are no reason to go up to it, nor to change the weapon."""
        left, was = self.left_of(a), f.get("left_at")
        if left is None:
            return
        if was is None or was[0] != a[0] or left > was[1]:
            f["left_at"] = a[0], left
        elif was[1] - left >= 0.15:
            f.update(left_at=(a[0], left), worked=0, at_it=0)

    def count_burst(self, f, tick):
        """A burst holds the trigger HOLD ticks, and samples come closer than that: each counts for the
        ticks since the last one."""
        s = self.s
        full = min(HOLD, max(0, tick - f.get("burst", -1000))) / 15.0
        for k in ("at_it", "on_it", "worked", "dry"):
            f[k] = f.get(k, 0) + full
        f["burst"], f["bursts"], s["pulls"] = tick, f["bursts"] + 1, s.get("pulls", 0) + 1
        if s.get("fresh") is not None:
            s["fresh_bursts"] = s.get("fresh_bursts", 0) + full

    def let_go(self):
        """The trigger up, if it is held."""
        if not self.s.get("trigger"):
            return []
        self.s["trigger"] = False
        return [(0, "up right-trigger")]

    def single(self):
        """Whether the weapon in hand is known to fire once a pull of the trigger."""
        return self.s.get("weapon") is not None and self.s.get("pulled", {}).get(self.s["weapon"], 0) >= 2

    def pull_ticks(self):
        """(ticks from pull to pull of a weapon that fires once a pull, and of each with the trigger down);
        port/winplay's rule for the weapons gives those of the weapon in hand."""
        return PULL, PULL_ON

    def trigger(self, f, tick, fire):
        """The trigger held from fire ticks on, or pulled again and again (pull_ticks) where the weapon in hand fires
        once a pull."""
        s, held = self.s, self.s.get("trigger")
        s["trigger"] = True
        if not self.single():
            self.weigh_pull(f, tick, fire, held)
            return [(fire, "down right-trigger"), (fire + HOLD, "up right-trigger")]
        first, (pull, pull_on) = f.get("tap"), self.pull_ticks()
        if first is None or not held or not -40 <= first - tick <= 20:
            first = tick + fire
        while first + pull <= tick:
            first += pull
        f["tap"] = first
        lines = [] if tick < first + pull_on else [(0, "up right-trigger")]
        for k in range(3):
            down = first + k * pull - tick
            if down + pull_on > 0:
                lines += [(max(0, down), "down right-trigger"), (down + pull_on, "up right-trigger")]
        return lines

    def weigh_pull(self, f, tick, fire, held):
        """Whether the weapon in hand fires once a pull is told by its rounds: 4 at the most gone in each of two holds
        of 30 ticks, where the others use 10."""
        s, was = self.s, f.get("hold")
        weapon, now = s.get("weapon"), (s.get("rounds") or (None,))[0]
        if fire > 0:
            f.pop("hold", None)             # (put off again at each sample, it is not held yet)
        elif not held or was is None or was[0] != weapon or None in (weapon, now, was[2]) or now > was[2]:
            f["hold"] = weapon, tick, now
        elif tick - was[1] >= 30:
            f["hold"], known, gone = (weapon, tick, now), s.setdefault("pulled", {}), was[2] - now
            if now and gone and not s.get("energy"):
                known[weapon] = known.get(weapon, 0) + 1 if gone <= 4 else 0
            if self.single():
                self.log("t%d %d rounds gone in %d ticks of the trigger held: this weapon fires once a pull" % (
                    tick, gone, tick - was[1]))

    def other_weapon(self, f, tick):
        """The button for the other weapon, where the one in hand reads dry and the other does not, or has done
        SWAP_AFTER full bursts at one target; else None."""
        s, (now, other) = self.s, self.s.get("rounds") or (None, None)
        if self.burster(tick):
            s["swapped"] = tick
        elif now == 0 and other and due(s, "swapped", tick, 60):
            s["swapped"], f["at_it"] = tick, 0
            self.log("t%d the weapon in hand is dry, another has %d rounds: that one" % (tick, other))
        # (nor back to one whose rounds burst)
        elif f["at_it"] >= SWAP_AFTER and not (now and other == 0) and not s.get("blades") and not (
                s.get("on_deck") is not None and s.get("blast", -1) != -1):
            f["at_it"] = 0
            self.log("t%d %d bursts at one target: the other weapon" % (tick, SWAP_AFTER))
        else:
            return None
        return OTHER_WEAPON

    def throw(self, f, tick, pos, d, a):
        """The button for a grenade, at two enemies or more together or at a strong one, 2.5 to 7 away and no friend by
        them; else None. Not between the platform's walls, where it comes back."""
        s, others = self.s, self.s.get("actors") or ()
        if not (2.5 if s.get("on_deck") is None else 4.5) <= d <= 7.0 or f.get("throws", 0) >= THROWS or \
                not due(s, "threw", tick, THROW_EVERY):
            return None
        crowd = sum(1 for b in others if self.enemy(b[2]) and math.dist(b[3], a[3]) <= 2.0)
        strong = d >= 3.0 and (self.left_of(a) or 0.0) >= 1.5
        if crowd < 2 and not strong or any(not self.enemy(b[2]) and math.dist(b[3], pos) > 0.5 and
                                           math.dist(b[3], a[3]) <= 2.5 for b in others):
            return None
        s["threw"], f["throws"] = tick, f.get("throws", 0) + 1
        self.log("t%d a grenade at %d together, %.1f away" % (tick, crowd, d))
        return "press left-trigger 4t"

    # ---- the feet

    def feet(self, f, tick, pos, yaw, d, a, clear, crowd):
        """The next step, where none is under way: up to an enemy for a blow, back from one, or past a friend that stood
        in the line for 30 ticks."""
        if clear:
            f.pop("held", None)
        else:
            f.setdefault("held", tick)
        st, blow = f.get("step"), self.for_a_blow(f, d, a, pos, crowd)
        if st and st.get("dodge") and not clear:
            st = f.pop("step") and None
        if blow and (st is None or st.get("dodge")) and d > blow and self.footing(pos, heading(pos, a[3])):
            self.step_up(f, tick, pos, a)
        elif st is None and not blow and d <= self.o["step_away"]:
            self.step_back(f, a[3], pos, tick)
        elif st is None and not clear and tick - f["held"] >= 30:
            self.step_past(f, tick, pos, yaw)

    def for_a_blow(self, f, d, a, pos, crowd):
        """How near the unit goes up to the enemy for a blow; 0 where it does not: with both weapons dry, or with one
        nearly beaten that the last bursts did nothing to. Not into a crowd, nor with a low shield, but at arm's length
        blows are all that a unit with dry weapons has."""
        left, dry = self.left_of(a), self.dry()
        empty = dry and (not f.get("harm") or f.get("dry", 0) >= 2)
        if not self.o["charge"] or abs(a[3][2] - pos[2]) > 1.0 or a[1] in levels.ARMOURED.get(self.goal, ()):
            return 0.0
        if empty and d <= 2.2:
            return 0.9
        ready = empty or f.get("worked", 0) >= self.o["charge"] and (left is None or left <= 0.7)
        return 0.8 * self.o["melee"] if ready and d <= 5.0 and (crowd < 3 or dry) and self.shield_now() >= 0.5 else 0.0

    def tell_fight(self, f, tick, d, a, err):
        """A line on the fight every 50 ticks."""
        if not due(f, "said", tick, 50):
            return
        f["said"], left = tick, self.left_of(a)
        self.log("t%d fighting actor %d (squad %s team %d) %.1f away: the view %+.0f degrees off to the side, %+.0f "
                 "up; %d bursts so far; its sight of the unit %s, its body and shield %s; rounds %s, another "
                 "weapon's %s" % (
                     tick, a[0], a[1], a[2], d, *err, f["bursts"], "-" if len(a) < 5 or a[4] is None else a[4],
                     "-" if left is None else "%.2f" % left,
                     *("-" if n is None else n for n in self.s.get("rounds") or (None, None))))

    # ---- on the move

    def moving(self, tick, pos):
        """Outside a fight, once the sample's walk is decided: the view and the trigger on the nearest enemy that
        sees the unit, while the feet go on along the push under way. What it did is kept in s["going"], as a fight's
        is. True while it fires."""
        s, g = self.s, self.s.setdefault("going", {})
        a = self.passing_target(tick, pos, g)
        now, other = s.get("rounds") or (None, None)
        if a and now == 0:
            if other and due(s, "swapped", tick, 60):
                self.change_weapon(tick)
            a = None
        if a is None:
            self.moving_over(tick, g)
            return False
        self.moving_at(tick, g, a)
        yaw, pitch = s.get("view") or self.view(s["fw_seen"])
        if self.stood(g, tick):
            return True
        pace = self.ticks_a_second()
        x, y, long, err = self.aim(g, a, pos, yaw, pitch)
        lines = [(0, "stick right %.3f %.3f" % (x, y)), (long * pace, "stick right 0 0")]
        on, clear = self.on_target(g, a, pos, err), not self.in_line(a, math.dist(a[3], pos), pos)
        if on and clear and (not s.get("trigger") or tick - g["down"] < HOLD_MOST or self.single()):
            if not s.get("trigger"):
                g["down"] = tick
            lines += self.trigger(g, tick, 0)
        else:
            lines += self.let_go()
        self.send_timed(lines + self.walk_on(tick, pos, yaw), pace, g)
        return True

    def passing_target(self, tick, pos, g):
        """The enemy to fire at in passing, or None: not with something better to do for the hands or the view,
        nor on a retreat until it stands, for the feet follow the view as that turns, and the unit would go
        back at half its pace."""
        s, goal = self.s, self.goal
        if s.get("team") is None or goal in levels.NO_SHOTS or (s.get("fight") or {}).get("on") or \
                (s.get("pending") or {}).get("careful") or \
                s.get("retreat") is not None and s.get("retreat_stood") != tick or \
                0 <= tick - s.get("aligning", -1000) <= ALIGNED or \
                "rush" in s or s.get("take") or "climb" in s or self.dry():
            return None
        no_use = (*levels.ARMOURED.get(goal, ()), *(level3.UNDYING_SQUADS if goal in level3.UNDYING else ()))
        foes = [a for a in self.foes(pos, FAR if self.early() else self.o["fight_range"], levels.HIGH.get(goal, 3.0))
                if self.sees(a) and a[1] not in no_use and not self.left_alone(a)]
        return min(foes, key=lambda a: (math.dist(a[3], pos) * (0.67 if a[0] == g.get("target") else 1.0),
                                        a)) if foes else None

    def moving_at(self, tick, g, a):
        """The target taken note of, and what it lost."""
        s, left = self.s, self.left_of(a)
        if g.get("since") is None or g.get("last", tick) > tick:
            g.update(since=tick, n=0, harm=0.0, down=tick)
        if g.get("target") != a[0]:
            g.update(target=a[0], left=None)
        if left is not None and g.get("left") is not None and left < g["left"] - 0.004:
            g["harm"] += g["left"] - left
        g.update(left=left, last=tick, n=g["n"] + 1)
        s["moving_at"] = tick
        for k in ("tilt", "turn"):
            s.pop(k, None)

    def moving_over(self, tick, g):
        """Nobody to fire at: the trigger let go, and the look stick, or the view would turn on under the walk's next
        push; ten ticks later what it did is told and forgotten."""
        fights = (self.s.get("fight") or {}).get("on")
        if self.s.get("trigger") and not fights:
            self.send(["+0 " + line for _, line in self.let_go()])
        aim = g.pop("aim", None)
        if aim and not fights and not self.s.keys() & {"turn", "tilt"} and \
                self.now < aim["at"] + self.felt_after(self.running_pace()) + aim["long"]:
            self.send(["+0 stick right 0 0"])
        if g.get("since") is None or tick - g["last"] <= 10:
            return
        if g["n"] >= 5:
            self.log("t%d fired on the move for %d ticks: %.2f of body and shield taken; %s" % (
                tick, g["last"] - g["since"], g["harm"], self.aim_held(g)))
        self.s["going"] = {"slow": g["slow"]} if "slow" in g else {}

    def walk_on(self, tick, pos, yaw):
        """The move stick for what is left of the walk's push, turned as the view turns."""
        pend = self.s.get("pending")
        over = pend["t0"] + pend["n"] - tick if pend else 0
        if over <= 0:
            return [(0, "stick left 0 0")]
        way = heading(pos, pend["target"]) - math.radians(yaw)
        return [(0, "stick left %.3f %.3f" % move_stick(-math.sin(way), math.cos(way))), (over, "stick left 0 0")]
