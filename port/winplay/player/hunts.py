"""Walk the unit to enemies while it waits.

A hunt can begin while a script waits for a squad to die (waits.py), while the way file says that a wait is
too early (choosing.py), and at a door that is shut on the way or that somebody holds open (doors.py).

Give allies time to finish the fight. Then approach a nearby enemy directly or ask the planner for
a way to one. Start with hunt_step. It checks flight_waited to keep the unit near the vehicles
while it waits for a flight. On a moving deck, deck.py can call plan_hunt directly."""

from winplay.geometry import angle_change, angles, bearing, box_parts, flat, volume_inside
from winplay.player.common import (
    LEVEL_FIGHT_CLOSE, LEVEL_FIGHT_LEAST, LEVEL_HUNT_AFTER, LEVEL_HUNT_MOVED, LEVEL_SEARCH_READS, PLAN_HUNTS, STAND_FAR,
    STAND_FARTHER)
from winplay.player.pushes import reads_for
from winplay.player.riding import OBJECT_BIPED

HUNT_FAR = 15.0                 # maximum distance for a direct approach
LEVEL_HUNT_LEASH = 9.0          # beyond this radius, a direct approach must not lead farther from the stand
HUNT_INSIDE = 0.3               # aim this far inside LEVEL_FIGHT_CLOSE on a direct approach
HUNT_MIN_READS = 3              # shortest push toward the enemy, in gamepad reads
HUNT_BLOCKED = 6                # give up after this many consecutive blocked pushes
HUNT_NEARER, HUNT_STALE = 0.3, 8    # minimum improvement on the best distance, and pushes allowed without it
HUNT_LET = 40.0                 # seconds to skip that enemy on direct approaches, doubling on each failure up to eight times this
HUNT_MAX_DOUBLINGS = 3          # cap on successive doublings of HUNT_LET for one enemy
HUNT_ASIDE = 80.0               # degrees to turn aside when blocked
PLAN_HUNT_AGAIN = 60.0          # seconds before retrying an enemy after the planning limit
PLAN_HUNT_FAR = 45.0            # initial search radius for a planned approach


class Hunts:
    """The enemy walked to in a stand."""

    def fresh(self):
        self.hunt, self.hunts = None, []    # the hunt that is on; each one's note
        Hunts.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.hunt_left = {}                 # an enemy's index: until when it is left alone
        self.hunt_times = {}                # and how often it was
        self.plan_hunted = {}               # when a way to each was last asked for

    def begin_hunt(self, since, at):
        """Start the hunt clock at SINCE and centre the leash on AT.
        Pursuit, direct or by a planned way, can begin after LEVEL_HUNT_AFTER seconds.
          since, at         when the clock started, and the center of the leash
          index             the enemy walked to now, or None
          best, stale       that enemy's best distance so far, and the pushes since without a gain of HUNT_NEARER.
                            note_hunt() adds both with the first enemy
          blocked, before   the blocked pushes in a row, and the unit's place before the last push
          note              the hunt's entry in the report, None until the first target for a direct approach is chosen"""
        self.hunt = {"since": since, "at": list(at), "index": None, "blocked": 0, "before": None, "note": None}

    def end_hunt(self, why, second):
        h, self.hunt = self.hunt, None
        if h is not None and h["note"] is not None:
            h["note"]["to"], h["note"]["ended"] = round(second, 1), why

    def flight_waited(self):
        """Whether a deferred wait or the next goal calls for the unit to stay by the vehicles for a flight.
        The next goal can count before a script asks for it."""
        flies = self.rules("flies")
        return any(n["to"] is None and vol in flies and vol not in self.flown for (_, vol), n in self.early.items()) or \
            self.flight_next(flies)

    def flight_next(self, flies):
        """Does the next goal contain a flight whose "after" tests still fail?
        A script need not ask for it yet. With no recorded pass, use the box the unit stands in
        to identify the preceding goal."""
        if not flies or not self.goals() or self.unit_at is None:
            return False
        goals, afters = self.goals(), self.ways["afters"]
        for rank, group in enumerate(goals[1:]):
            for vol in group:
                rule = afters.get(vol) if vol in flies and vol not in self.flown else None
                if rule is None or self.globals_hold(rule["tests"]):
                    continue
                before = [v for v in goals[rank] if not isinstance(v, str)]
                if self.passed:
                    at_previous_goal = self.last_passed() in before
                else:
                    at_previous_goal = any(self.in_box(v, self.unit_at) for v in before)
                if at_previous_goal:
                    return True
        return False

    def in_box(self, vol, u):
        """Whether the point U is in volume VOL's box."""
        parts = box_parts(self.read_box(vol))
        return parts is not None and volume_inside(u, *parts)[0]

    def hunt_step(self, view, pad, now, second, r):
        """Asks the unit to step toward an enemy or asks the planner for a way to one.
        Returns True if it sends a walking push, requests a plan or waits for an answer or a retry.
        A plan ready to walk is left in self.current_way for the caller's next pass."""
        h, u = self.hunt, r.get("unit centre")
        if self.flight_waited() or h is None or not self.fight_on or self.vital is None or u is None or \
                second - h["since"] < LEVEL_HUNT_AFTER:
            return False
        enemies = self.enemies()
        if any(o["distance"] <= LEVEL_FIGHT_CLOSE and self.in_sight(o) for o in enemies):
            return False
        # A direct step needs a horizontal bearing. The planner can still try another floor.
        foes = [o for o in enemies if 0 < o["distance"] <= HUNT_FAR and self.hunt_left.get(o["index"], 0.0) <= second]
        if self.planned is not None or not foes:
            return self.plan_hunt(second, r)
        if not any(self.in_sight(o) for o in foes) and self.plan_hunt(second, r):
            return True
        o = next((o for o in foes if o["index"] == h["index"]), foes[0])
        self.note_hunt(h, o, second, r)
        if self.hunt_vain(h, o, u):
            times = self.hunt_times[o["index"]] = self.hunt_times.get(o["index"], 0) + 1
            self.hunt_left[o["index"]] = second + HUNT_LET * 2 ** min(times - 1, HUNT_MAX_DOUBLINGS)
            h["note"]["let be"] += 1
            h["index"], h["blocked"], h["before"] = None, 0, None
            return False
        reads = reads_for(o["distance"] - LEVEL_FIGHT_CLOSE + HUNT_INSIDE, self.pace(), LEVEL_SEARCH_READS, HUNT_MIN_READS)
        want = angle_change(angles(r["direction"])[1], bearing(u, o["at"]))
        # On odd blocked counts try a jump if safe. On even counts from 2 on alternate sides.
        aside = h["blocked"] >= 2 and h["blocked"] % 2 == 0
        jump = h["blocked"] % 2 == 1 and self.blind_jump(u, o["at"])
        if aside:
            want += HUNT_ASIDE if h["blocked"] % 4 == 0 else -HUNT_ASIDE
        h["before"] = list(u)
        h["note"]["pushes"] += 1
        self.walk_by(view, pad, now, second, r, want, reads,
                     "the level: to an enemy the script waits for (%d reads%s, %.2f away)" % (
                         reads, ", to the side" if aside else ", with a jump" if jump else "", o["distance"]),
                     jump=1 if jump else None)
        return True

    def note_hunt(self, h, o, second, r):
        """Track progress toward enemy O in hunt H and record blocked pushes.
        Start fresh progress counters when the target changes. Keep one report entry for the hunt."""
        if o["index"] != h["index"]:
            h["index"], h["blocked"], h["before"], h["best"], h["stale"] = o["index"], 0, None, o["distance"], 0
        elif o["distance"] <= h["best"] - HUNT_NEARER:
            h["best"], h["stale"] = o["distance"], 0
        else:
            h["stale"] += 1
        if h["note"] is None:
            h["note"] = {"run second": round(second, 1), "place": self.frame_place(r["unit centre"]), "pushes": 0,
                         "blocked": 0, "let be": 0, "to": None, "ended": None}
            self.hunts.append(h["note"])
            self._row(second, "the script waits for a squad's end: to the nearest enemy, %.2f away" % o["distance"], r)
        if h["before"] is not None:
            h["blocked"] = h["blocked"] + 1 if flat(h["before"], r["unit centre"]) < LEVEL_HUNT_MOVED else 0
            h["note"]["blocked"] += 1 if h["blocked"] else 0

    @staticmethod
    def hunt_vain(h, o, u):
        """Whether the enemy O is to be left alone: the pushes at it gain nothing, or lead too far from the stand."""
        ahead = [u[k] + (o["at"][k] - u[k]) / o["distance"] for k in (0, 1)]
        return h["blocked"] >= HUNT_BLOCKED or h["stale"] >= HUNT_STALE or \
            flat(ahead, h["at"]) > max(LEVEL_HUNT_LEASH, flat(u, h["at"]))

    def hunt_distance_factor(self, second):
        """Return the multiplier for search radius and route length based on time without contact."""
        return STAND_FARTHER if self.nobody(second) >= STAND_FAR else 1.0

    def plan_hunt(self, second, r):
        """Ask for a way to the nearest eligible enemy on any floor, or collect the pending answer.
        Widen the search after STAND_FAR seconds waiting for a squad without contact or other activity.
        Return True while planning or retrying.
        A pending plan is for an enemy when its key is a number, the enemy's index. A wait's key is a pair."""
        if self.planner is None or self.current_way is not None:
            return False
        if self.planned is not None and isinstance(self.planned["key"], int):
            return self.take_plan(second, r) is None
        far = PLAN_HUNT_FAR * self.hunt_distance_factor(second)
        for o in self.others:
            i = o["index"]
            if o["kind"] == OBJECT_BIPED and not o["peace"] and o["body"] >= LEVEL_FIGHT_LEAST and o["distance"] <= far and \
                    (LEVEL_FIGHT_CLOSE < o["distance"] or not self.in_sight(o)) and (
                        self.plan_tries.get(i, 0) < PLAN_HUNTS or
                        second - self.plan_hunted.get(i, second) >= PLAN_HUNT_AGAIN):
                self.plan_hunted[i] = second
                return self.ask_plan(i, {"to": list(o["at"]), "near": True,
                                         "avoid": self.edge_holes() + list(self.things.values())}, second, r)
        return False
