"""Control the unit's aim, weapons and steps in a fight and fire at enemies during a walk.

Start at aim_and_fire for a fight. It coordinates movement with shots, blows, grenades and weapon changes.
Start at moving for shots at a passing enemy while the unit continues its walk."""
import math

from driver import levels
from driver.aim import degrees_up
from driver.enemies import SWARM
from driver.fight import AMBUSH_REACH
from driver.geometry import bearing, flat, half_turn, heading
from driver.levels import level3
from driver.steps import FRIEND_WAIT, hold_way
from driver.view import PITCH_WITHIN, look_lines
from driver.weapons import OTHER_WEAPON

PULL_UP = 3                 # ticks that the trigger is up between two pulls
MAX_FIRE_DELAY_TICKS = 8    # how far ahead to schedule a shot at the end of a turn
# ticks the trigger is held on after a sample, and at a stretch: a weapon that charges fires as it is let go
HOLD, HOLD_MOST = 15, 45
BLOW_EVERY, THROW_EVERY = 25, 90
THROWS = 3                  # grenades in one fight
SWAP_AFTER = 12             # full bursts at one target before the other weapon
ALIGNED = 25                # ticks after a look at something in which the view is left alone
WALK_VIEW = ("tilt", "turn")  # changes to the view that aiming cancels


def due(f, name, tick, every):
    """Return True if EVERY ticks or more have passed since f[name], the tick at which the thing was last done.
    A name that f does not have counts as tick -1000."""
    return tick - f.get(name, -1000) >= every


class Shooting:
    """What a sample of a fight sends. Lines are given with the ticks from now they are due at (send_timed).
    f is the fight's state, s["fight"]. The class Fight in fight.py explains its counters. g is the like for shots on
    the move, s["moving_fire"]. a is the enemy fired at, an Actor of enemies.py, and d is how far away it is."""

    def aim_and_fire(self, f, tick, pos, yaw, pitch, d, a, seeing):
        """One sample of a fight with the enemy a, d away: the view, the hands and the feet."""
        pace = self.running_pace()
        self.forget(WALK_VIEW)
        if self.stood(f, tick):
            return
        self.step_over(f, pos, tick)
        self.dodge(f, tick, pos, d, a)
        x, y, push_seconds, err = self.aim(f, a, pos, yaw, pitch)
        f["pushes"] += 1
        on, clear = self.on_target(f, a, pos, err), not self.in_line(a, d, pos)
        lines = self.hands(f, tick, pos, d, a, on, clear, int(math.ceil(push_seconds * pace)))
        lines += look_lines((x, y), push_seconds * pace)
        self.feet(f, tick, pos, yaw, d, a, clear, len(seeing))
        self.send_timed(lines + self.step_lines(f, tick, self.turning(f, yaw, err, pace)), pace, f)
        self.tell_fight(f, tick, d, a, err)

    @staticmethod
    def on_target(f, a, pos, err):
        """Whether the view is on the enemy, so many degrees off its middle: a near one is wide."""
        far = max(flat(a.place, pos), 0.1)
        on = abs(err[0]) <= math.degrees(math.atan2(0.25, far)) + 1.5 and \
                abs(err[1]) <= math.degrees(math.atan2(0.3, far)) + 1.5
        f["aimed"] = f.get("aimed", 0) + (1 if on else 0)
        return on

    def in_line(self, a, d, pos):
        """Whether a friend stands nearer than the enemy a, within 10 degrees of the line to it."""
        way = bearing(pos, a.place)
        return any(not self.enemy(b.team) and 0.3 < math.dist(b.place, pos) < d and
                   abs(half_turn(bearing(pos, b.place) - way)) <= 10.0
                   for b in self.s.get("actors") or ())

    # ---- the hands

    def hands(self, f, tick, pos, d, a, on, clear, soon):
        """Return timed commands for a blow, a weapon change, a grenade or the triggers.
        Fire now if the view is on target and the shot is clear and worth taking. Otherwise the unit
        may start firing when the current push of the look stick ends, soon ticks from now.
        A weapon change or grenade takes priority over a blow or a shot."""
        s, fire = self.s, None              # (the ticks from now the trigger is held from)
        explosive = self.holds_blast()
        no_shot = self.blade_in_hand() or s.get("cooling") or self.no_shot(f, pos, d, a, explosive)
        self.weigh_harm(f, a)
        # (a blow goes over a small creature, and lets the left hand's weapon fall)
        fires_near = bool((s.get("left") or a.squad == SWARM) and (s.get("rounds") or (0,))[0])
        if clear and on and d <= self.o["melee"] and not fires_near and due(f, "blow", tick, BLOW_EVERY):
            f["blow"], f["blows"] = tick, f["blows"] + 1
            lines = [(0, "press b-button 4t")]
        else:
            lines = []
            if clear and on and not no_shot:
                fire = 0
                self.count_burst(f, tick)
            elif (clear and soon <= MAX_FIRE_DELAY_TICKS and not no_shot and not explosive
                  and (fires_near or d > self.o["melee"])):
                fire = soon
        now, other = s.get("rounds") or (None, None)
        press = self.other_weapon(f, tick) if fire == 0 or now == 0 and other or explosive and \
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

    def no_shot(self, f, pos, d, a, explosive):
        """Return True to skip a shot that may go to waste or hurt the unit.
        With explosive rounds, skip shots at enemies that cannot see the unit, at targets less than 2 units
        away and between the platform's walls. With other rounds, skip a shot if the enemy cannot see the unit
        and "on_it" counts at least two full bursts. The count resets when the target moves more than 0.5 units
        from its recorded place. Allow the shot within ambush range at an ambush. A wall often blocks the shot."""
        if explosive and (d < 2.0 or self.s.get("on_deck") is not None):
            return True
        return a.sight in (0, -1) and (explosive or f.get("on_it", 0) >= 2 and
                                       not (d <= AMBUSH_REACH and self.ambush(pos)))

    def weigh_harm(self, f, a):
        """Track the target's remaining body strength and shield.
        A loss of at least 0.15 resets the burst counts for approaching the target and changing weapons.
        Bursts that hurt the target give the unit a reason to keep firing from here."""
        left, (record, was) = self.left_of(a), f.get("left_at") or (None, None)
        if left is None:
            return
        if record != a.record or left > was:
            f["left_at"] = a.record, left
        elif was - left >= 0.15:
            f.update(left_at=(a.record, left), worked=0, at_it=0)

    def count_burst(self, f, tick):
        """Count this firing sample in f["bursts"] and update the counters that measure full bursts.
        A full burst holds the trigger for HOLD ticks. Samples can come closer together, so each adds
        only the fraction of a burst since the previous sample, up to one full burst."""
        s = self.s
        full = min(HOLD, max(0, tick - f.get("burst", -1000))) / HOLD
        for k in ("at_it", "on_it", "worked", "dry"):
            f[k] = f.get(k, 0) + full
        f["burst"], f["bursts"] = tick, f["bursts"] + 1
        if s.get("fresh") is not None:
            s["fresh_bursts"] = s.get("fresh_bursts", 0) + full

    def let_go(self):
        """The trigger up, if it is held, and the left hand's with it."""
        if not self.s.get("trigger"):
            return []
        self.s["trigger"] = False
        return [(0, "up right-trigger")] + [(0, "up left-trigger")] * self.s.pop("left_trigger", False)

    def single(self):
        """Whether the weapon in hand fires once a pull of the trigger."""
        weapon = self.s.get("in_hand")
        return bool(weapon and weapon.pull)

    def pull_ticks(self):
        """Return (ticks between pulls, ticks held down per pull) for a weapon that fires once per pull.
        Leave the trigger up for PULL_UP ticks before the next scheduled pull.
        An early pull waits until the weapon can fire. Releasing it before then loses the shot."""
        pull = self.s["in_hand"].pull
        return pull, pull - PULL_UP

    def trigger(self, f, tick, fire):
        """Return the timed commands that hold the trigger from fire ticks on, or pull it again and again (pull_ticks)
        where the weapon in hand fires once a pull. Up to three pulls are sent ahead. f["tap"] is the tick of the pull
        that they count from. The row begins anew if the trigger was up, or if that tick is more than 40 ticks past or
        more than 20 ahead."""
        held, self.s["trigger"] = self.s.get("trigger"), True
        if not self.single():
            return self.with_both_triggers([(fire, "down right-trigger"), (fire + HOLD, "up right-trigger")])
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
        return self.with_both_triggers(lines)

    def other_weapon(self, f, tick):
        """The button for the other weapon when a change is due. Else None.
        Switch from a dry weapon if the other is better, or from an explosive weapon on deck if the other
        has rounds. Both changes require 60 ticks since the switch recorded in "swapped".
        When "at_it" reaches SWAP_AFTER full bursts, switch unless the unit carries a blade or an explosive
        weapon on deck. This switch leaves "swapped" unchanged. If the current weapon has rounds, also avoid
        this switch when the other reads empty or the left hand holds a weapon."""
        s, (now, other) = self.s, self.s.get("rounds") or (None, None)
        if self.burster(tick):
            s["swapped"] = tick
        elif now == 0 and self.other_is_better() and due(s, "swapped", tick, 60):
            s["swapped"], f["at_it"] = tick, 0
            self.log("t%d the weapon in hand is dry, another has %d rounds: that one" % (tick, other))
        # (nor back to one whose rounds burst)
        elif f["at_it"] >= SWAP_AFTER and not (now and (other == 0 or s.get("left"))) and not s.get("blades") and \
                not (s.get("on_deck") is not None and s.get("bursting", -1) != -1):
            f["at_it"] = 0
            self.log("t%d %d bursts at one target: the other weapon" % (tick, SWAP_AFTER))
        else:
            return None
        return OTHER_WEAPON

    def throw(self, f, tick, pos, d, a):
        """The button for a grenade, at two enemies or more together 2.5 to 7 away or at a strong one 3 to 7 away,
        unless a friend more than 0.5 from the unit is within 2.5 of the target. Else None.
        On the platform, 4.5 to 7 away. None at a swarm, which runs out from under it, nor with a
        weapon in the left hand, whose trigger it is, nor where it would come back from the crates before the unit."""
        s, others = self.s, self.s.get("actors") or ()
        if s.get("left") or a.squad == SWARM or not (2.5 if s.get("on_deck") is None else 4.5) <= d <= 7.0 or \
                f.get("throws", 0) >= THROWS or not due(s, "threw", tick, THROW_EVERY) or self.behind_crates(pos):
            return None
        crowd = sum(1 for b in others if self.enemy(b.team) and b.squad != SWARM and math.dist(b.place, a.place) <= 2.0)
        strong = d >= 3.0 and (self.left_of(a) or 0.0) >= 1.5
        if crowd < 2 and not strong or any(not self.enemy(b.team) and math.dist(b.place, pos) > 0.5 and
                                           math.dist(b.place, a.place) <= 2.5 for b in others):
            return None
        s["threw"], f["throws"] = tick, f.get("throws", 0) + 1
        self.log("t%d a grenade at %d together, %.1f away" % (tick, crowd, d))
        return "press left-trigger 4t"

    # ---- the feet

    def feet(self, f, tick, pos, yaw, d, a, clear, crowd):
        """The next step, which may cut a dodge short, up to an enemy for a blow, back from one, in from an edge, or past a
        friend that blocks the shot for 30 ticks. If the shot stays blocked, retry after 15 ticks."""
        if clear:
            f.pop("held", None)
        else:
            f.setdefault("held", tick)
        st, blow = f.get("step"), self.for_a_blow(f, d, a, pos, crowd)
        if st and st.get("dodge") and not clear:
            f.pop("step")
            st = None
        if blow and (st is None or st.get("dodge")) and d > blow and self.footing(pos, heading(pos, a.place)):
            self.step_up(f, tick, pos, a)
        elif st is None and self.step_in(f, pos, tick):
            pass
        elif st is None and not blow and d <= self.o["step_away"]:
            self.step_back(f, a.place, pos, tick)
        elif st is None and not clear and tick - f["held"] >= FRIEND_WAIT:
            self.step_past(f, tick, pos, yaw)

    def for_a_blow(self, f, d, a, pos, crowd):
        """Return the distance at which to stop approaching for a blow, or zero to stay back.
        Consider approaching when both weapons are dry, when the unit keeps a blade in hand or when
        repeated bursts do little against a nearly beaten enemy or one whose strength is unknown.
        Enter a crowd only with dry weapons or the blade. With a low shield, do so only at close range.
        Never approach a swarm creature for a blow. Avoid a blow while the unit has ammunition and
        holds a weapon in its left hand, since the blow makes it drop that weapon."""
        blade = self.blade_in_hand() and not self.other_is_better()
        left, dry = self.left_of(a), self.dry() or blade
        empty = blade or dry and (not f.get("harm") or f.get("dry", 0) >= 2)
        if not self.o["charge"] or abs(a.place[2] - pos[2]) > 1.0 or a.squad in levels.ARMOURED.get(self.goal, ()) or \
                a.squad == SWARM or self.s.get("left") and not dry:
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
                     tick, a.record, a.squad, a.team, d, *err, f["bursts"], "-" if a.sight is None else a.sight,
                     "-" if left is None else "%.2f" % left,
                     *("-" if n is None else n for n in self.s.get("rounds") or (None, None))))

    # ---- on the move

    def moving(self, tick, pos):
        """Outside a fight, once the sample's walk is decided, the view and the trigger on a near enemy that sees
        the unit, favoring the last target, while the feet go on along the push under way. What it did is kept in
        s["moving_fire"], separate from the fight. True while it aims or fires."""
        s, g = self.s, self.s.setdefault("moving_fire", {})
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
        yaw, pitch = s.get("view") or self.view(s["facing"])
        if self.stood(g, tick):
            return True
        pace = self.ticks_a_second()
        x, y, push_seconds, err = self.aim(g, a, pos, yaw, pitch)
        lines = look_lines((x, y), push_seconds * pace)
        on, clear = self.on_target(g, a, pos, err), not self.in_line(a, math.dist(a.place, pos), pos)
        if on and clear and not s.get("cooling") and (
                not s.get("trigger") or tick - g["down"] < HOLD_MOST or self.single()):
            if not s.get("trigger"):
                g["down"] = tick
            lines += self.trigger(g, tick, 0)
        else:
            lines += self.let_go()
        self.send_timed(lines + self.walk_on(tick, pos, self.turning(g, yaw, err, pace)), pace, g)
        return True

    def passing_target(self, tick, pos, g):
        """The enemy to fire at in passing, or None: not with something better to do for the hands or the view,
        nor on a retreat until it stands, for the feet follow the view as that turns, and the unit would go
        back at half its pace."""
        s, goal = self.s, self.goal
        if s.get("team") is None or goal in levels.NO_PASSING_SHOTS or (s.get("fight") or {}).get("on") or \
                (s.get("pending") or {}).get("careful") or \
                s.get("retreat") is not None and s.get("retreat_stood") != tick or \
                0 <= tick - s.get("aligning", -1000) <= ALIGNED or \
                "rush" in s or s.get("take") or "climb" in s or self.dry() or self.blade_in_hand():
            return None
        no_use = (*levels.ARMOURED.get(goal, ()), *(level3.UNDYING_SQUADS if goal in level3.UNDYING else ()))
        foes = [a for a in self.foes(pos, self.fight_reach(), levels.HIGH.get(goal, 3.0))
                if self.sees(a) and a.squad not in no_use and not self.left_alone(a)]
        if s.get("tilt"):
            # The walk waits for a level view. A shot far up or down would tilt it again at every sample.
            foes = [a for a in foes if abs(degrees_up(a.place, pos, self.aims_below(a.squad))) <= PITCH_WITHIN]
        return min(foes, key=lambda a: (math.dist(a.place, pos) * (0.67 if a.record == g.get("target") else 1.0),
                                        a)) if foes else None

    def moving_at(self, tick, g, a):
        """Record the passing target and track its combined body and shield.
        Add a decrease to the running total only if it exceeds 0.004 between successive readings.
        When the target changes, start measuring the new target's losses and keep the total so far."""
        s, left = self.s, self.left_of(a)
        if g.get("since") is None or g.get("last", tick) > tick:
            g.update(since=tick, n=0, harm=0.0, down=tick)
        if g.get("target") != a.record:
            g.update(target=a.record, left=None)
        if left is not None and g.get("left") is not None and left < g["left"] - 0.004:
            g["harm"] += g["left"] - left
        g.update(left=left, last=tick, n=g["n"] + 1)
        s["moving_at"] = tick
        self.forget(WALK_VIEW)

    def moving_over(self, tick, g):
        """End fire on the move when there is no passing target.
        Release the trigger unless a fight is active. Stop an unfinished aiming turn so the view
        does not keep turning during the next push. Leave the view alone during a fight or when
        the walk controls it. After more than ten ticks without a target, log runs of at least
        five samples and clear the record except for "slow"."""
        fights = (self.s.get("fight") or {}).get("on")
        if self.s.get("trigger") and not fights:
            self.send(["+0 " + line for _, line in self.let_go()])
        aim = g.pop("aim", None)
        if aim and not fights and self.s.keys().isdisjoint(WALK_VIEW) and \
                self.now < aim["at"] + self.felt_after(self.running_pace()) + aim["long"]:
            self.send(["+0 stick right 0 0"])
        if g.get("since") is None or tick - g["last"] <= 10:
            return
        if g["n"] >= 5:
            self.log("t%d fired on the move for %d ticks: %.2f of body and shield taken; %s" % (
                tick, g["last"] - g["since"], g["harm"], self.aim_held(g)))
        self.s["moving_fire"] = {"slow": g["slow"]} if "slow" in g else {}

    def walk_on(self, tick, pos, turning):
        """The move stick for what is left of the walk's push, its way kept in the world as the view turns (hold_way)."""
        pend = self.s.get("pending")
        over = pend["t0"] + pend["n"] - tick if pend else 0
        if over <= 0:
            return [(0, "stick left 0 0")]
        return hold_way(heading(pos, pend["target"]), turning, over)
