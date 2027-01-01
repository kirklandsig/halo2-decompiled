"""port/winplay/driver_rules/armoured.py: enemies that blows and shots from the front do next to nothing to.

When the nearest enemy is armored and the unit has ammunition, it can step back farther and fire.
It looks for grenades and can throw them at an armored enemy. At a volume goal it may run past one
if the unit has nothing to fire or no unarmored enemies are nearby.

It also stocks up on grenades in the quiet before a place that sends in the next enemies: those come close together."""

import collections
import math
import struct

from winplay.driver_rules import Rule, goal_now
from winplay.driver_rules.arms import (
    LOOK_EVERY, PLACE_AT, WALK_STEPS, WAY_TICKS, beside, drop_later, lately, loose, no_nearer, since_when, step_of,
    straight)
from winplay.driver_rules.stretches import CLEAR, NEAR

EQUIPMENT_READ_SIZE = PLACE_AT + struct.calcsize("<3f")
EQUIPMENT_KIND = 3              # the kind of what is taken up by walking over it, grenades above all, in the list of objects

# Which squads count as armored. The pair in the twelfth level's last hall needs no trial: {goal: its squads}.
# A goal there is 9000 and the number of its trigger volume (port/play/driver/levels/later.py)
KNOWN = {9075: (225,), 9018: (225,), 9047: (225,)}
BLOWS = 5                       # this many close blows in one count mark a small squad as armored
BLOW_LITTLE = 0.1               # restart the count when body and shield together fall by more than this from its first reading
BLOWS_KEPT = 1500               # ticks after which blows without effect are forgotten
SQUAD_MOST = 2                  # largest squad to mark or keep marked unless known to be armored at this goal
HARM = 0.3                      # for other squads also drop it if a member loses at least this much
# What stands in for a strength that was not read, at the last look and at this one. No loss is seen then,
# unless the other reading lies outside this range by HARM or more
UNREAD_BEFORE, UNREAD_NOW = 0.0, 9.0
BLOW_REACH = 1.0                # a blow at an enemy farther off than this may have missed, and does not count

# the fight with one, in the game's lengths and ticks
KEEP_APART = 4.5                # the unit steps back from one that is nearer than this
THROW_FROM, THROW_TO = 3.0, 8.0     # distance limits for a throw at an armored enemy
THROW_EVERY = 60                # ticks between two grenades
GRENADES_STOCK = 4              # with fewer, stock up at a CLEAR goal while calm,
MUCH_NEARER = 2.5               # each while the nearest enemy is so many times as far away
GRENADES_WANTED = 25.0          # with at most one grenade left, look for more if an armored enemy is this near,
GRENADE_FIRST = 9.0             # one so near even before it goes on fighting,
ENEMY_BESIDE = 2.5              # unless an enemy is as near as this

# the run past one
RUN_NEAR = 6.0                  # an armored enemy must be this near for a run past it
RUN_TICKS = 500                 # time limit in ticks passed to the driver for a run
RUN_PAUSE = 300                 # add this to RUN_TICKS for the minimum time between starts


def held_up(s, handle, far, tick):
    """Return True if the unit stops making progress on its straight walk to a grenade.
    Restart the progress check for a different grenade, when the tick goes backward or when more than
    LOOK_EVERY ticks pass between checks, as can happen during a fight."""
    walk = s.get("bomb_walk")
    if not walk or walk["to"] != handle or not 0 <= tick - walk["last"] <= LOOK_EVERY:
        walk = s["bomb_walk"] = {"to": handle}
    walk["last"] = tick
    return no_nearer(walk, far, tick)


Grenade = collections.namedtuple("Grenade", "handle place")      # loose equipment taken for one


class Armored(Rule):
    """The driver's fights with them."""

    USES = ("calm", "dry", "enemy", "fetches_first", "fight", "later_go", "later_sample", "later_walk", "log",
            "looks_again", "memory", "pool", "push", "run_for", "throw", "where")
    NEEDS = ("levels.ARMORED",)

    # ---- the grenades

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        if self.s.get("later") and tick is not None and pos is not None and "play" in self.s:
            self.look_for_grenades(tick, reads, pos)
        return super().later_sample(seconds, tick, reads, scripts, pos, fw)

    def grenade_reach(self, tick, pos):
        """How far off the unit fetches a grenade from, or 0 if it wants none: from anywhere near with hardly one left and an
        armored enemy about. To stock up before a place that sends in more enemies, only one MUCH_NEARER than any enemy."""
        s = self.s
        hard, have, around = s.get("armored") or (), s.get("grenades"), s.get("actors") or ()
        if have is None:
            return 0.0
        if sum(have) <= 1 and any(a.squad in hard and math.dist(a.place, pos) <= GRENADES_WANTED for a in around):
            return math.inf
        if sum(have) >= GRENADES_STOCK or goal_now(self) not in CLEAR or not self.calm(tick):
            return 0.0
        return min((math.dist(a.place, pos) for a in around if self.enemy(a.team)), default=math.inf) / MUCH_NEARER

    def look_for_grenades(self, tick, reads, pos):
        """Choose the nearest loose equipment in reach, which is taken for a grenade.
        The unit walks over it to pick it up."""
        s, reach = self.s, self.grenade_reach(tick, pos)
        went = s.setdefault("bombs_went", {})
        drop_later(went, tick)
        if not reach or s.get("bomb") and math.dist(s["bomb"].place, pos) > reach:
            s["bomb"] = None
        if reach and self.looks_again("bombs_looked", tick):
            was, equipment = s.get("bomb"), loose(self, reads, EQUIPMENT_KIND, EQUIPMENT_READ_SIZE)
            near = [Grenade(handle, place) for handle, place, _ in equipment
                    if beside(place, pos) and math.dist(place, pos) <= reach and not lately(went, handle, tick)]
            g = s["bomb"] = min(near, key=lambda g: math.dist(g.place, pos), default=None)
            if g and (not was or was.handle != g.handle):
                self.log("t%d %d grenades in hand, %d lie near: one %.1f away at %s" % (
                    tick, sum(s["grenades"]), len(near), math.dist(g.place, pos), self.where(g.place)))

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        s, g = self.s, self.s.get("bomb")
        if not g or step_of(self, goal) not in WALK_STEPS:
            super().later_walk(seconds, tick, reads, pos, fw, goal)
            return
        far, plain = math.dist(g.place[:2], pos[:2]), straight(self, pos, g.place)
        if far < 0.4 or tick - since_when(s, "bomb_way", g.handle, tick) > WAY_TICKS or plain and held_up(s, g.handle, far, tick):
            s["bombs_went"][g.handle], s["bomb"] = tick, None       # (come to, or out of reach)
            s.pop("bombs_looked", None)                             # allow another search at the next sample
            super().later_walk(seconds, tick, reads, pos, fw, goal)
        elif plain:
            self.push(pos, fw, g.place, 8, tick, "later")
            s.pop("pending", None)
            s["later_moves"] = True
        else:
            self.later_go(seconds, tick, reads, pos, fw, ("foe", g.handle), {"point": tuple(g.place), "near": 0.3})

    def throw(self, f, tick, pos, d, a):
        # Return a grenade press for an armored target in range if a grenade is ready and no friend is too close.
        # Otherwise return None for an armored target. Leave other targets to the driver.
        # The driver normally looks for a group or a target at least 3 away with at least 1.5 of body and shield.
        s = self.s
        if a.squad not in s.get("armored", ()):
            return super().throw(f, tick, pos, d, a)
        friend_there = any(not self.enemy(b.team) and math.dist(b.place, pos) > 0.5 and math.dist(b.place, a.place) <= 2.0
                           for b in s.get("actors") or ())
        if friend_there or not THROW_FROM <= d <= THROW_TO or not any(s.get("grenades") or ()) or \
                0 <= tick - s.get("threw", -THROW_EVERY) < THROW_EVERY:
            return None
        s["threw"] = tick
        self.log("t%d a grenade at an armored one, %.1f away, %s left of it" % (tick, d, a.left))
        return "press left-trigger 4t"

    # ---- the fight

    def fight(self, seconds, tick, pos, fw, *more, **named):
        # Return False where something comes before the fight: a grenade to fetch, or a run past an armored enemy.
        # Otherwise call the driver's fight with some of its inputs changed for this one call.
        # With nothing to fire, leave out armored squads and individuals with at least BLOWS ineffective blows.
        # With ammunition and an armored enemy nearest, set step_away to KEEP_APART and melee range to zero.
        # Only then remove the armored squads from the table for this goal during the call.
        # The driver otherwise considers members of those squads only within step_away.
        # Afterwards put the options, the actors and the table back, and count a blow that was struck.
        s, around = self.s, self.s.get("actors")
        if not s.get("later"):
            return super().fight(seconds, tick, pos, fw, *more, **named)
        bomb = s.get("bomb")
        if bomb and math.dist(bomb.place, pos) <= GRENADE_FIRST and not any(
                self.enemy(a.team) and math.dist(a.place, pos) <= ENEMY_BESIDE for a in around or ()):
            return False                        # fetch the nearby grenade first
        hard = self.note_armored(tick, around or ())
        if self.runs_past(seconds, tick, pos, around or (), hard):
            return False
        if self.dry():
            s["actors"] = [a for a in around or () if a.squad not in hard and s["unhurt"].get(a.record, {}).get("n", 0) < BLOWS]
        usual, before = self.o, (s.get("fight") or {}).get("blows", 0)
        goal, known = goal_now(self), self.parts.levels.ARMORED
        table = known.get(goal, ())
        near = min((a for a in around or () if self.enemy(a.team)), key=lambda a: math.dist(a.place, pos), default=None)
        if near and near.squad in hard and not self.dry():
            # (step back from farther off and allow shots beyond step_away)
            s["at_armor"], self.o = True, dict(usual, step_away=KEEP_APART, melee=0.0, charge=0, dry=0)
            known[goal] = tuple(q for q in table if q not in hard)
        try:
            return super().fight(seconds, tick, pos, fw, *more, **named)
        finally:
            self.o, s["actors"] = usual, around
            if s.pop("at_armor", None):
                known[goal] = table
            self.note_blow(tick, pos, before)

    def runs_past(self, seconds, tick, pos, around, hard):
        """Start a run past a nearby armored enemy toward a trigger volume and return True if the run starts.
        Run only if there are no nearby unarmored enemies or the unit has nothing to fire.
        Fetch a weapon first if needed. Wait RUN_TICKS + RUN_PAUSE ticks between starts, even if the run ends early.
        Before the first run wait RUN_PAUSE ticks. Skip the wait if the clock goes back before the previous start."""
        s, dry = self.s, self.dry()
        one = any(a.squad in hard and math.dist(a.place, pos) <= RUN_NEAR for a in around)
        others = any(self.enemy(a.team) and a.squad not in hard and math.dist(a.place, pos) <= NEAR for a in around)
        if not one or others and not dry or self.fetches_first(tick, pos) or not isinstance(goal_now(self), int) or \
                0 <= tick - s.get("ran_past", -RUN_TICKS) < RUN_TICKS + RUN_PAUSE:
            return False
        s["ran_past"] = tick
        self.run_for(seconds, tick, pos, "%s, and one beside it that blows do not hurt" % (
            "nothing in hand" if dry else "nobody else to fight"), RUN_TICKS)
        return True

    def note_armored(self, tick, around):
        """Return the armored squads and update the driver's table of squads to avoid at each goal.
        Take a squad off again when it has more than SQUAD_MOST members, or when one of them lost HARM or more
        since the last look: the blows may just have missed.
        Keep squads known to be armored at this goal regardless of those readings."""
        s, goal, known = self.s, goal_now(self), self.parts.levels.ARMORED
        sure = KNOWN.get(goal, ())
        s["unhurt"] = dict((k, v) for k, v in s.get("unhurt", {}).items() if 0 <= tick - v["t"] < BLOWS_KEPT)
        hard, marks, was = s.setdefault("armored", set()), s.setdefault("armored_at", set()), s.get("hard_left", {})
        hard.update(sure)
        left = s["hard_left"] = dict((a.record, a.left) for a in around if a.squad in hard and a.left is not None)
        for squad in list(hard):
            if squad in sure:
                continue
            members = [a.record for a in around if a.squad == squad]
            if len(members) <= SQUAD_MOST and not any(
                    was.get(record, UNREAD_BEFORE) - left.get(record, UNREAD_NOW) >= HARM for record in members):
                continue
            hard.discard(squad)
            for g in [g for g, q in marks if q == squad]:
                known[g] = tuple(q for q in known.get(g, ()) if q != squad)
                marks.discard((g, squad))
            self.log("t%d squad %s is not armored after all" % (tick, squad))
        for squad in sorted(hard - set(known.get(goal, ()))):
            known[goal] = tuple(known.get(goal, ())) + (squad,)
            marks.add((goal, squad))
        return hard

    def note_blow(self, tick, pos, before):
        """Count blows at close quarters since the target's last clear loss of strength.
        The BLOWS-th marks its squad as armored if no more than SQUAD_MOST of the squad are there."""
        s, f = self.s, self.s.get("fight") or {}
        around, unhurt = s.get("actors") or (), s["unhurt"]
        a = next((a for a in around if a.record == f.get("target")), None)
        if not a or f.get("blows", 0) <= before or a.left is None or math.dist(a.place, pos) > BLOW_REACH:
            return
        if not isinstance(a.squad, int):
            return                              # (a small creature, over which blows go, or one whose squad was not read)
        v = unhurt.get(a.record)
        if not v or a.left < v["left"] - BLOW_LITTLE:
            v = unhurt[a.record] = {"n": 0, "left": a.left}
        v["n"], v["t"] = v["n"] + 1, tick
        if v["n"] == BLOWS and sum(b.squad == a.squad for b in around) <= SQUAD_MOST:
            self.log("t%d %d blows took nothing from actor %d (squad %s): not gone up to, and let be with nothing in hand" % (
                tick, BLOWS, a.record, a.squad))
            s["armored"].add(a.squad)
