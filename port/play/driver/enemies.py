"""Read the game's actors, identify enemies and pursue those a script waits for.
Start with actors for each reading, foes for the list of enemies and hunt for the walk toward one.

For an ordinary Actor, record is its index in the game's actor list. For a swarm creature, record is its
object handle. A swarm can share one actor's sight. sight measures how well the actor sees the unit.
A value of 0 means it cannot see the unit. A value of -1 means it knows nothing about the unit.
left is its remaining body and shield combined. sight and left are None when unread.
rides is True when the driver reads a parent object, as in a vehicle or at a mounted gun. The unit can fire at
a rider but does not hunt it on foot. A boarding goal can send the unit to an enemy's vehicle."""
import collections
import math
import struct

from driver import levels, watches
from driver.geometry import box_at, half_turn, heading
from driver.levels import later, level3, level4, level6, level7
from driver.objects import NONE, PARENT, POSITION_SIZE, WORLD_MIDDLE, has_parent, strictly_inside_world, valid_place
from driver.watches import triple

Actor = collections.namedtuple("Actor", "record squad team place sight left rides", defaults=(None, None, False))
SWARM = "swarm"             # the squad of a small creature of a swarm (swarms.py)

MAX_VITALITY_READING = 1e5  # ignore implausible body and shield readings
HUNT_FOR = 900              # ticks one enemy is gone to at most
UNSEEN = 45                 # ticks an enemy must not have seen the unit before a fight passes over it
IDLE = 300                  # ticks with nobody to go to before those left alone are enemies again
AT_ITS_BACK = 5.0           # a hit removes the nearest seeing enemy within this distance from the list left alone
KNOWN_MOST = 4096           # more than the actors can know of
HALF_HIGH = 0.35            # how far under its middle the place of a unit that sits is put (standing: geometry.UNIT_MIDDLE)
# A positive sum of body and shield this low suggests protection from death.
# The game uses this threshold for the body alone (k_vitality_floor_threshold in object_vitality_floor.cpp).
VITALITY_FLOOR = 0.0002


class Enemies:
    """The actors as the driver sees them."""

    def actors(self, tick, reads, pos, fw):
        """Read the game's actors into s["actors"], a swarm's creatures one by one, and see whether the unit has been hit.
        This also calls weapon_in_hand, which can change the weapon. When actors are read, log who is near after
        150 ticks since the last report or at a loss of more than 0.02 of the shield."""
        s, own, sights = self.s, reads.get(watches.TEAM), self.sights(reads)
        s["actors"] = self.read_actors(reads, sights) + self.swarmers(reads, sights)
        if any(self.sees(a) for a in self.foes(pos, 12.0)):
            s["seen_at"] = tick
        self.weapon_in_hand(tick, reads)
        s["team"] = own & 0xffff if isinstance(own, int) else None
        much = self.hit(tick, pos)
        if s["actors"] and (much or tick - s.get("actors_at", -1000) >= 150):
            s["actors_at"] = tick
            self.tell_actors(tick, pos, fw, much)

    def read_actors(self, reads, sights):
        """Every watched actor in use with a valid unit position and an integer team reading."""
        got = []
        for i in range(watches.ACTORS_WATCHED):
            used, _, squad, place, team, vitality = watches.actor_specs(i)
            place, team, squad, vitality = triple(reads.get(place)), reads.get(team), reads.get(squad), \
                    watches.vitality(reads.get(vitality))
            if reads.get(used) and valid_place(place) and isinstance(team, int):
                left = None
                if vitality and all(abs(x) <= MAX_VITALITY_READING for x in vitality):
                    left = vitality.body + vitality.shield
                got.append(self.seated_there(reads, Actor(
                    i, squad & 0xffff if isinstance(squad, int) else None, team & 0xffff, place, sights.get(i), left)))
        return got

    def actor_unit_address(self, reads, a):
        """Where the record of an actor's unit lies in the game's memory, or None."""
        return self.record_address(reads, reads.get(watches.actor_specs(a.record).unit))

    def world_middle(self, address):
        """The center of the unit whose record lies at an address, in the world, or None. A unit that sits in something has
        its own position counted from that."""
        middle = triple(self.memory(address + WORLD_MIDDLE, POSITION_SIZE)) if address else None
        return middle if strictly_inside_world(middle) else None

    def seated_there(self, reads, a):
        """An actor whose unit sits in a vehicle or at a mounted gun, marked as riding and with a place of the world, a
        little below its center. If the center cannot be read its place stays the one counted from the vehicle. Any other
        actor is returned as it is."""
        address = self.actor_unit_address(reads, a)
        raw = self.memory(address, PARENT + 4) if address else None
        if raw is None or not has_parent(raw):
            return a
        middle = self.world_middle(address)
        return a._replace(place=(*middle[:2], middle[2] - HALF_HIGH) if middle else a.place, rides=True)

    def sights(self, reads):
        """How well each actor sees the player's unit, by its record: 0 for not at all, -1 where it knows nothing of it.
        Each has a chain of what it knows of, and the records of all of them are read in one go."""
        unit, at, used = (reads.get(w) for w in (watches.UNIT_INDEX, watches.KNOWN, watches.KNOWN_HIGH_WATER))
        if not all(isinstance(v, int) for v in (unit, at, used)) or unit & NONE == NONE or not 0 < used <= KNOWN_MOST:
            return {}
        raw, got = self.memory(at, watches.KNOWN_SIZE * used), {}
        for i in range(watches.ACTORS_WATCHED) if raw else ():
            here, left = reads.get(watches.first_known(i)), used
            while isinstance(here, int) and left and (here & NONE) < used:
                what, sees, here = struct.unpack_from(watches.KNOWN_FIELDS, raw, watches.KNOWN_SIZE * (here & NONE))
                left -= 1
                if what == unit & 0xffffffff:
                    got[i] = sees
                    break
            else:
                if isinstance(here, int) and here & NONE == NONE:
                    got[i] = -1
        return got

    def hit(self, tick, pos):
        """Record the tick of a hit in s["hit_at"]. Measure losses since the last vitality reading this method processed.
        Return True if the unit loses more than 0.02 of its shield.
        A loss of more than 0.002 of shield or body counts as a hit. Blame the nearest enemy that sees the unit
        and save its position in s["hit_by"]. If no enemy sees the unit, leave that position unchanged.
        If the attacker is close enough, stop leaving it alone."""
        s, now = self.s, self.s.get("vitality")
        was = s.get("vitality_before")
        if now is None:
            return False
        s["vitality_before"] = now
        if was is None or not (now.shield < was.shield - 0.002 or now.body < was.body - 0.002):
            return False
        s["hit_at"] = tick
        by = min((a for a in self.foes() if self.sees(a)), key=lambda a: (math.dist(a.place, pos), a.place), default=None)
        if by:
            s["hit_by"] = by.place
            if math.dist(by.place, pos) <= AT_ITS_BACK:
                s.get("left_alone", {}).pop(by.record, None)
        return now.shield < was.shield - 0.02

    def tell_actors(self, tick, pos, fw, much):
        """To the log: the count by team, and of the nearest six within 30 the squad, team, distance, bearing from the
        unit's facing (left is positive), height over the unit, sight, and place."""
        s, teams, words = self.s, {}, []
        for a in s["actors"]:
            teams[a.team] = teams.get(a.team, 0) + 1
        for d, a in sorted((math.dist(a.place, pos), a) for a in s["actors"])[:6]:
            if d <= 30:
                bearing = math.degrees(heading(pos, a.place) - heading((0.0, 0.0), fw))
                words.append("squad %s team %d %.1f away at %+.0f degrees, %+.1f high, sight %s, at %s" % (
                    a.squad, a.team, d, half_turn(bearing), a.place[2] - pos[2], "-" if a.sight is None else a.sight,
                    self.where(a.place)))
        self.log("t%d actors%s: %d read (own team %s; by team %s)%s" % (
            tick, " as the shield falls" if much else "", len(s["actors"]), s["team"],
            ", ".join("%d: %d" % (t, n) for t, n in sorted(teams.items())), "; nearest: " + "; ".join(words)
            if words else ""))

    # ---- which of them count

    def enemy(self, team):
        """Whether a team is one to fight: none of the player's own (kept in s["team"]) nor of its
        friends in this level."""
        if self.s.get("team") is None or team == self.s["team"]:
            return False
        if self.s.get("later"):
            return team not in later.LEVELS[self.s["later"]]["friends"]
        friends = {6: level6.FRIENDS, 7: level7.FRIENDS}.get(self.level, level3.FRIENDS)
        return team not in friends

    def foes(self, pos=None, far=None, high=None):
        """The enemies read; with pos those no farther than far from it, and no more than high above or below."""
        return [a for a in self.s.get("actors") or () if self.enemy(a.team) and
                (pos is None or math.dist(a.place, pos) <= far) and
                (high is None or abs(a.place[2] - pos[2]) <= high)]

    def wanted(self, foes):
        """Of these actors those of the squads the goal waits for (ONLY), while there are any; else all."""
        squads = levels.ONLY.get(self.goal, ())
        return [a for a in foes if a.squad in squads] or foes

    @staticmethod
    def sees(a):
        """Whether the actor's sight of the unit is read and more than nothing."""
        return (a.sight or 0) > 0

    @staticmethod
    def left_of(a):
        """What is left of the actor's body and shield together, or None where that is not read."""
        return a.left

    @staticmethod
    def past_harm(a):
        """Whether it looks as if nothing more can be taken from the actor: what is left of its body and shield is not zero
        but as low as a script that protects it from death lets it go. Two of the crew in the fifth level's yard are so
        until their vehicle has come through."""
        return a.left is not None and 0.0 < a.left <= VITALITY_FLOOR

    def hidden(self, a, d, tick):
        """Return True if the fight should skip enemy a at distance d because it cannot see the unit.
        A wall often blocks its view. Beyond step_away, skip it after UNSEEN ticks without sight of the unit.
        At closer range, require at least 150 ticks without sight and more than 150 ticks since the last hit.
        Never skip an enemy whose sight is unread or one within melee range whose squad the script requires (ONLY)."""
        blind = self.s.setdefault("blind", {})
        if a.sight is None or a.sight > 0 or d <= self.o["melee"] and a.squad in levels.ONLY.get(self.goal, ()):
            blind.pop(a.record, None)
            return False
        since = blind.setdefault(a.record, tick)
        if since > tick:                    # (of a later game time, the level set back since)
            since = blind[a.record] = tick
        still = tick - since >= 150 and tick - self.s.get("hit_at", -10000) > 150
        return tick - since >= UNSEEN and (d > self.o["step_away"] or still)

    def calm(self, tick):
        """Shield at least 90 percent or unread, and more than 150 ticks since the last recorded hit."""
        return self.shield_now(1.0) >= 0.9 and tick - self.s.get("hit_at", -10000) > 150

    def alone(self, pos):
        """Return True if no enemy is within fight_range and within 1.5 of the unit's height."""
        return not self.foes(pos, self.o["fight_range"], 1.5)

    def ambush(self, pos):
        """Whether the unit is where it fires at enemies that do not see it too, as far as AMBUSH_REACH: in the box the
        goal has in AMBUSH, before a room full of them with their backs turned."""
        s = self.s
        if "goal" not in s or "origin" not in s or self.goal not in levels.AMBUSH:
            return False
        x0, x1, y0, y1, z0, z1 = levels.AMBUSH[self.goal]
        x, y, z = self.frame(pos)
        return x0 <= x <= x1 and y0 <= y <= y1 and z0 <= z <= z1

    # ---- going to them

    def forget_spent(self, tick):
        """Let the unit hunt enemies in s["left_alone"] again after IDLE ticks without a hunt.
        This lets it finish a group that a script waits for when it finds nobody else to pursue.
        Restart the count if time goes backward or more than 60 ticks pass between calls."""
        s, (since, last) = self.s, self.s.get("hunt_idle") or (tick, tick)
        if not 0 <= tick - last <= 60:
            since = tick
        s["hunt_idle"], waited = (since, tick), tick - since
        if waited < IDLE:
            return
        if not 0 <= tick - s.get("nobody_told_at", tick - 900) < 900:
            s["nobody_told_at"] = tick
            self.log("t%d nobody to go to for %d ticks; the enemies read: %s" % (tick, waited, "; ".join(
                "squad %s at %s" % (a.squad, self.where(a.place)) for a in self.foes()) or "none"))
        if s.get("left_alone"):
            self.log("t%d nobody to go to for %d ticks: the %d left alone are enemies again" % (
                tick, waited, len(s["left_alone"])))
            s.pop("hunt_idle")
            s.pop("left_alone")

    def hunt_when_healed(self, seconds, tick, pos, fw, reach):
        """Hunt only with a full or nearly full shield. Return True if the hunt takes this sample,
        including the sample when the unit arrives. Otherwise count the time without a hunt."""
        if self.healed() and self.hunt(seconds, tick, pos, fw, reach):
            return True
        self.forget_spent(tick)
        return False

    def hunt(self, seconds, tick, pos, fw, reach):
        """Walk toward an enemy within reach when a script waits for a group to fall.
        Favor nearby enemies on the same floor that the unit has tried less often.
        Aim for the place where the chosen enemy stood. Choose again if the enemy no longer qualifies
        or more than HUNT_FOR ticks have passed. A fight takes over when an enemy is near.
        Return True while approaching and on arrival. Return False if there is nobody to pursue."""
        s, h, foes = self.s, self.s.get("hunted"), self.to_hunt(pos, reach)
        if h and (not 0 <= tick - h["t0"] <= HUNT_FOR or not any(a.record == h["who"] for a in foes)):
            self.reset_walk()
            h = None
        if h is None:
            if not foes:
                return False
            tried = s.setdefault("hunts", {})
            a = min(foes, key=lambda a: math.dist(a.place, pos) + 4.0 * abs(a.place[2] - pos[2]) + 10.0 * tried.get(a.record, 0))
            tried[a.record] = tried.get(a.record, 0) + 1
            self.reset_walk()
            h = s["hunted"] = {"t0": tick, "who": a.record, "box": box_at(a.place, 1.0), "way": self.hunt_way(a.place, pos)}
            self.log("%.1f s t%d: to the enemy %d (squad %s) at %s, %.1f away, from %s%s" % (
                seconds, tick, a.record, a.squad, self.where(a.place), math.dist(a.place, pos), self.where(pos), ", by a planned way"
                if h["way"] else ""))
        s.pop("hunt_idle", None)
        if self.approach("hunt", h["box"], pos, fw, tick, seconds, {"hunt": h["way"]} if h.get("way") else None):
            self.reset_walk()
        return True

    def to_hunt(self, pos, reach):
        """The enemies that may be gone to: not those left alone where they stand, nor a swarm, which comes by itself,
        nor one in a vehicle. In the tower's rooms, use the room bounds and an upper height limit."""
        goal = self.goal
        foes = [a for a in self.wanted(self.foes()) if a.squad != SWARM and not a.rides and
                math.dist(a.place, pos) <= reach and not self.left_alone(a)]
        room = level7.ROOMS.get(goal) if self.level == 7 else None
        if room:
            x0, x1, y0, y1 = room
            return [a for a in foes if a.place[2] - pos[2] <= max(2.5, levels.HIGH.get(goal, 0.0)) and
                    x0 <= a.place[0] <= x1 and y0 <= a.place[1] <= y1]
        # (none that flies over the lower room, nor one in its side openings, whose floors end over nothing)
        if self.level in (6, 7):
            return [a for a in foes if a.place[2] - pos[2] <= 3.0 and abs(a.place[1]) <= 8.8]
        return foes

    def hunt_way(self, p, pos):
        """Return a planned route toward the enemy at p, or None if no route helps.
        Cut each route in HUNTS at its nearest waypoint to p. Keep it only if that point is less than
        4 away, counting height differences four times. Choose the remaining route that comes closest
        to the unit. Return None if its last waypoint is already the one nearest the unit."""
        hunts = level4.HUNTS if self.level == 4 else ()
        if self.level == 7 and self.goal == "core7":
            hunts = level7.HUNTS
        elif self.level == 6 and p[2] >= 41.9 and pos[2] <= 41.9:
            hunts = level6.HUNTS            # (up to the ring round the lower room)
        ways = [way[:k + 1] for way in hunts for k in (self.nearest_point(way, p),) if self.off_place(way[k], p) < 4.0]
        if not ways:
            return None
        way = min(ways, key=lambda w: self.off_place(w[self.nearest_point(w, pos)], pos))
        return way if self.nearest_point(way, pos) < len(way) - 1 else None
