"""Decide when to fight, which enemy to attack and when to stop.
Start with Fight.fight. Fight.fight_with lists possible targets. Fight.begins and Fight.fight_done
decide when the fight starts and ends. shooting.py and steps.py control the hands and feet."""
import collections
import math

from driver import levels
from driver.enemies import AT_ITS_BACK, SWARM
from driver.geometry import flat
from driver.levels import level3, level7
from driver.look import LET_GO

FAR = 14.0                  # how far a fight goes after some lives lost at once (set_backs.py, early)
BLAST_FAR = 16.0            # and with a weapon whose rounds burst, which is for a group before that is near
# and how near one that does not see the unit is fired at before a room full of them: farther off the shots hit little
AMBUSH_REACH = 7.3
# one this near is fought even in the rest after a fight: a blow from behind can kill at once
CLOSE = 3.0
CROWD = 3                   # so many that see the unit begin a fight before the first hit
SWARM_FLOOR = 1.5           # a small creature this far above or below the unit is on another floor
# ticks a fight lasts at most (three times as long while it does harm), and those of the walk after it
MOST, REST = 450, 200
NO_USE = 150                # ticks without harm, the shield at least 0.8, after which a fight may be left
# ticks the current target counts as seeing the unit after any chosen target last saw it,
# and ticks a new target gets extra preference
KEEP_SIGHT, KEEP_TARGET = 40, 60
# On level three, fight the undying squads at range once either door opens this far.
UNDYING_DOORS, DOOR_OPENING = (445, 446), 0.3
# what one fight leaves for the next
KEPT = ("target", "picked", "target_at", "on_it", "worked", "sight_at", "burst", "aside", "slow", "left_at",
        "rest_until", "ended")
Near = collections.namedtuple("Near", "away actor")         # an enemy in reach, by its distance


class Fight:
    """Track successive fights in s["fight"]. "on" marks an active fight, "since" gives its first tick
    and "target" identifies the enemy's record.
    "at_it" and "worked" count bursts at the target. Both reset when the target changes or loses
    0.15 of body and shield combined. A weapon change can also reset "at_it" alone.
    Of these two counters, only "worked" carries over to the next fight.
    "dry" counts bursts since the last detected damage and "on_it" counts bursts while the target
    stays in place. These counters measure full bursts, including fractions of a burst."""

    def fight(self, seconds, tick, pos, fw, stand=False):
        """Start or continue a fight for this sample. Return True if the caller should skip the other actions.
        The unit stops walking, aims at a nearby enemy and fires when it can. At the end of a retreat,
        stand lets the unit start another fight without resting."""
        s = self.s
        if not self.o["fight"] or s.get("team") is None:
            return False
        f = self.fight_so_far(tick)
        yaw, pitch = s.get("view") or self.view(fw)
        if not f.get("on") and self.view_turning(tick, yaw, pitch):
            return False
        foes, seeing, hidden_count = self.fight_with(tick, pos, f)
        near = max(self.o["fight_near"], levels.NEAR.get(self.goal, 0.0), AMBUSH_REACH if self.ambush(pos) else 0.0,
                   self.fight_reach() if seeing and (self.early() or self.holds_blast()) else 0.0)
        if not f.get("on"):
            if not self.begins(tick, pos, f, foes, seeing, near, stand):
                return False
            f = self.begin_fight(seconds, tick, pos, f, foes)
        why = self.fight_done(tick, f, foes, near)
        if why:
            self.fight_end(tick, why)
            return False
        f["none"] = 0 if foes else f["none"] + 1
        if not foes:
            if f["none"] < 3 and not hidden_count:
                return True
            why = "%d near, none that sees the unit" % hidden_count if hidden_count else "no enemy near"
            self.fight_end(tick, why)
            return False
        d, a = self.target(tick, f, foes, seeing, near)
        if not self.leave_alone(tick, f, d, a):
            self.aim_and_fire(f, tick, pos, yaw, pitch, d, a, seeing)
        return True

    def fight_so_far(self, tick):
        """The state of the fight; begun again where it is of a later game time, the level set back since."""
        s, f = self.s, self.s.setdefault("fight", {})
        if f.get("since", 0) <= tick and (f.get("step") or {}).get("t0", 0) <= tick:
            return f
        for k in ("hit_at", "actors_at", "threw", "swapped"):
            if s.get(k, 0) > tick:
                s.pop(k)
        for k in ("left_alone", "weapons_lying", "weapons_tried", "take", "fresh", "turn"):
            s.pop(k, None)
        self.send(["+0 stick right 0 0"])
        s["fight"] = {}
        return s["fight"]

    # ---- whom

    def fight_reach(self):
        """How far off an enemy is fought. On the fifth level's platform nothing that bursts is fired."""
        if self.holds_blast() and self.s.get("on_deck") is None:
            return BLAST_FAR
        return FAR if self.early() else self.o["fight_range"]

    def left_alone(self, a):
        """Whether an enemy stands where the fight left it alone."""
        return math.dist(a.place, self.s.get("left_alone", {}).get(a.record, (1e9, 0.0, 0.0))) <= 0.5

    def fight_with(self, tick, pos, f):
        """Return the possible targets, those counted as seeing the unit, and the count of enemies that fail
        the sight test or are unreachable swarm creatures. A wall often explains a loss of sight.
        The current target counts as seeing the unit for KEEP_SIGHT ticks after a selected target
        last sees it. Changing targets does not reset that timer.
        Both lists contain (distance, actor) pairs. Sort by distance. Unless a target is within
        arm's reach, put the second list first and keep distance order within each group."""
        s, goal, arm = self.s, self.goal, self.o["step_away"]
        reach, high = self.fight_reach(), levels.HIGH.get(goal, 3.0)
        if goal == "aboard5":
            high = 1.2 if s.get("on_deck") is not None else 2.4         # (its two floors are 1.8 apart)
        if goal in ("last", "aboard5") and self.dry():
            reach = min(reach, 2.2)         # (with nothing to fire only blows are left: the walk goes up to them)
        elif goal in levels.RUN_DRY and (self.dry() or s.get("plate7") and flat(pos, level7.LIFT) > 2.5):
            # (past everybody but one beside it: with nothing to fire, or away from the middle of the shaft's lift)
            reach = min(reach, 1.2)
        foes = sorted(Near(math.dist(a.place, pos), a) for a in self.wanted(self.foes()))
        foes = [x for x in foes if x.away <= reach and abs(x.actor.place[2] - pos[2]) <= high and
                not self.left_alone(x.actor) and not self.past_harm(x.actor)]
        ambush = self.ambush(pos)
        hidden = [x for x in foes if self.out_of_reach(x.actor, pos) or
                  not (ambush and x.away <= AMBUSH_REACH) and self.hidden(x.actor, x.away, tick)]
        no_use = tuple(levels.ARMOURED.get(goal, ()))
        if goal in level3.UNDYING and not any((self.device(n) or 0.0) >= DOOR_OPENING for n in UNDYING_DOORS):
            no_use += tuple(level3.UNDYING_SQUADS)
        foes = [x for x in foes if x not in hidden and (x.away <= arm or x.actor.squad not in no_use)]
        if goal in levels.SHELTER:
            # (a shot would only tell a vehicle's crew where the unit hides)
            foes = [x for x in foes if not x.actor.rides]
        if goal in levels.DASH:
            foes = [x for x in foes if x.actor.place[2] - pos[2] <= levels.DASH[goal][0]]
        # (a sight reads nothing for a sample and is back at the next: the target of now counts on for a while)
        seeing = [x for x in foes if self.sees(x.actor) or x.actor.record == f.get("target") and
                  tick - f.get("sight_at", -1000) <= KEEP_SIGHT]
        if seeing and foes[0].away > arm:
            foes = seeing + [x for x in foes if x not in seeing]
        return foes, seeing, len(hidden)

    def out_of_reach(self, a, pos):
        """Whether neither a shot nor a blow reaches a small creature of a swarm. They run straight at the unit, and
        gather on the floor under it if it stands on a walkway. With nothing left to fire a blow goes over them."""
        return a.squad == SWARM and (self.dry() or abs(a.place[2] - pos[2]) > SWARM_FLOOR)

    def target(self, tick, f, foes, seeing, near):
        """Choose a target and return (distance, actor). Keep the previous target if it still qualifies and
        is close enough to the first choice. During goal aboard5, a wounded enemy nearby can
        take priority beyond arm's reach. If the same target loses more than 0.004 between calls,
        add the loss to "harm", note the tick in "harm_at" and set "dry" back to 0."""
        s, arm, (first_away, _) = self.s, self.o["step_away"], foes[0]
        d, a = foes[0]
        for far, foe in seeing if seeing and first_away > arm else foes:
            if foe.record == f.get("target") and (far <= max(1.5 * first_away, min(near, 2.0 * first_away)) or
                                              tick - f.get("picked", -1000) <= KEEP_TARGET and far <= 2.0 * first_away):
                d, a = far, foe
        if d > arm and self.goal == "aboard5":
            # (by the platform the nearly beaten first: whoever turns to whole ones has the fire of all)
            weak = [x for x in foes if x.away <= first_away + 2.5 and self.left_of(x.actor) is not None and
                    self.left_of(x.actor) <= 0.8]
            if weak:
                d, a = min(weak, key=lambda x: self.left_of(x.actor) + (0.0 if x.actor.record == f.get("target") else 0.2))
        if f.get("target") != a.record:
            f.pop("sight_at", None)
            f.update(target=a.record, picked=tick, target_at=None, at_it=0, worked=0, dry=0, left=None)
        if self.sees(a):
            f["sight_at"] = tick
        left = self.left_of(a)
        if left is not None and f.get("left") is not None and left < f["left"] - 0.004:
            f["dry"], f["harm"], f["harm_at"] = 0, f.get("harm", 0.0) + f["left"] - left, tick
            if s.get("fresh_bursts"):
                s["fresh_bursts"] = 0
        f["left"] = left
        return d, a

    def leave_alone(self, tick, f, d, a):
        """Whether the target is left alone while it stays where it is. Bursts take nothing from it and it is far enough
        away, or it stood still under eight of them and nothing has hit the unit for 250 ticks."""
        s, hit = self.s, tick - self.s.get("hit_at", -10000)
        if self.o["dry"] and self.left_of(a) is not None and f.get("dry", 0) >= self.o["dry"] and \
                d > self.o["step_away"] and \
                not (d <= AT_ITS_BACK and (self.dry() or self.sees(a) and hit <= 60)):
            self.log("t%d actor %d, %.1f away, lost nothing to %d full bursts (its sight of the unit %s): left alone "
                     "while it stays there" % (
                tick, a.record, d, int(f["dry"]), "-" if a.sight is None else a.sight))
            f["dry"] = 0
        else:
            if not f.get("target_at") or math.dist(a.place, f["target_at"]) > 0.5:
                f["target_at"], f["on_it"] = a.place, 0
            if f["on_it"] < 8 or hit <= 250:
                return False
            self.log("t%d actor %d stood still under %d full bursts and hit nothing: left alone while it stays there" %
                     (tick, a.record, int(f["on_it"])))
            f["on_it"] = 0
        s.setdefault("left_alone", {})[a.record] = a.place
        return True

    # ---- from when to when

    def begins(self, tick, pos, f, foes, seeing, near, stand):
        """Whether a fight begins: an enemy near, or any in reach after a recent hit or when a crowd sees the unit.
        A stand or an ambush skips the rest, and one close or a hit since with one near cuts it short."""
        if not foes:
            return False
        first_away, hit_at = foes[0].away, self.s.get("hit_at", -10000)
        if tick < f.get("rest_until", 0) and not stand and not self.ambush(pos) and first_away > CLOSE and \
                not (first_away <= near and hit_at > f.get("ended", 0)):
            return False
        return tick - hit_at <= 150 or first_away <= near or len(seeing) >= CROWD

    def begin_fight(self, seconds, tick, pos, f, foes):
        """Start a fight and return its state. Keep the fields in KEPT from the previous fight.
        Release the controls and cancel the remaining steps of the walk."""
        s = self.s
        f = s["fight"] = dict({k: f[k] for k in KEPT if k in f}, on=True, since=tick, bursts=0, pushes=0, none=0,
                              at_it=0, blows=0, steps=0, dodges=0, foes0=len(self.foes()))
        self.send(LET_GO)
        for k in ("turn", "pending", "climb", "rested"):
            s.pop(k, None)
        self.log("%.1f s t%d: a fight begins at %s: %d enemies within %.1f, the first %.1f away%s" % (
            seconds, tick, self.where(pos), len(foes), self.fight_reach(), foes[0].away,
            ", the shield hit" if tick - s.get("hit_at", -10000) <= 150 else ""))
        return f

    def fight_done(self, tick, f, foes, near):
        """Return the reason to end the fight now, or None to continue.
        The time limit triples if enemies remain and the unit has damaged a target within 120 ticks."""
        s, long, first_away = self.s, tick - f["since"], foes[0].away if foes else 1e9
        good = bool(foes) and tick - f.get("harm_at", -10000) <= 120
        if long > MOST * (3 if good else 1):
            return "its most ticks"
        if long >= 100 and tick - s.get("hit_at", -10000) > 250 and not good and first_away > near:
            return "the shield not hit for 250 ticks"
        if foes and first_away > self.o["step_away"] and tick - max(f["since"], f.get("harm_at", 0)) >= NO_USE and \
                self.shield_now() >= 0.8 and self.goal not in level3.WAVES:
            return "the shield holds"
        return None

    def fight_end(self, tick, why):
        """End an active fight and start the rest period.
        Release the triggers and both sticks and cancel pending commands from the last sample.
        If why is "the shield is low", the words Goals.in_danger gives in a retreat, release the triggers and the look
        stick only.
        Keep the retreat's first move command in effect."""
        s, f = self.s, self.s.get("fight")
        if not f or not f.get("on"):
            return
        f.update(on=False, rest_until=tick + REST, ended=tick)
        f.pop("aim", None)
        f.pop("step", None)
        if why == "the shield is low":
            self.send(["+0 " + line for _, line in self.let_go()] + ["+0 stick right 0 0"])
        else:
            self.send(LET_GO)
        now = self.foes()
        self.log("t%d the fight ends (%s): %d ticks, %d bursts (%.2f of body and shield taken), %d blows, %d steps "
                 "away, %d look pushes; enemies read %d at its start, %d now, its last target's record %s; %s; %d "
                 "steps to the side, %.2f of its own body and shield lost" % (
                     tick, why, tick - f["since"], f["bursts"], f.get("harm", 0.0), f["blows"], f["steps"], f["pushes"],
                     f["foes0"], len(now),
                     "in use" if any(a.record == f.get("target") for a in now) else "gone", self.aim_held(f), f["dodges"],
                     f.get("lost", 0.0)))
