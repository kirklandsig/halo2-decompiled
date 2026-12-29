"""Find and collect weapons when the unit runs low on ammunition.

arm_step() walks directly to a nearby weapon when ammunition is scarce. fetch_step() can plan a detour
for a better supply and return to the interrupted way afterward."""

import collections

from winplay.geometry import flat
from winplay.memory import UNIT_CENTER
from winplay.player.arms import ROUND_COUNTS, WEAPON_ROUNDS, rounds_of
from winplay.player.common import (
    LEVEL_ARMS_AT, LEVEL_ARMS_HOLD, LEVEL_ARMS_PUSHES, LEVEL_FIGHT_RANGE, LEVEL_SHIELD_FULL, OBJECT_WEAPON_TYPES,
    WAY_HIGH, WAY_HOPS, WAY_JOIN)
from winplay.player.riding import VECTOR3
from winplay.player.way_walk import first_file_index, way_marks
from winplay.player.weapons import lies_free, weapon_barred, weapon_charge, weapon_kind, weapon_kinds

NOTES_KEPT = 60                 # the walks to a weapon that the report keeps, of each kind
# A unit with at most FEW rounds in all, or at most LEAST in one of its weapons, looks for another weapon within FAR (flat).
# The rounds of that one must exceed those of the held weapon with the fewest by over MORE.
# On a run a planned fetch goes no further than FAR either.
ARMS_FEW, ARMS_LEAST, ARMS_MORE, ARMS_FAR = 40, 10, 8, 6.0
ARMS_PROGRESS = 0.1             # a push must beat the best distance by more than this to reset the count
ARMS_VAIN = 4                   # so many pushes that came no nearer: a wall stands before it
ARMS_TRIES = 2                  # so often the button is held over it
ARMS_LET = 300.0                # then it is left alone for so long
BRIM_NEAR = 10                  # treat a weapon within this many rounds of its estimated capacity as full

# Limits for a planned fetch, in order. Total rounds held, minimum gain over the least-loaded weapon,
# horizontal distance, route length and height difference.
FETCH_UNDER, FETCH_MORE, FETCH_FAR, FETCH_LONG, FETCH_HIGH = 150, 60, 14.0, 22.0, 3.0
FETCH_RUN, FETCH_MOST = 9.0, 90.0   # route length limit while running, and time limit in seconds
FETCH_GAIN = 20                 # this gain in rounds counts as success even without a weapon swap
# Also cap route length at FETCH_ROUND times the direct distance, with a floor of FETCH_ROUND_LEAST.
FETCH_ROUND, FETCH_ROUND_LEAST = 3.0, 4.0
# A weapon within FETCH_BY needs only the gain FETCH_BY_MORE. With a low shield or an enemy close by, no other counts.
FETCH_BY, FETCH_BY_MORE = 4.0, 16
FETCH_CALM = 9.0                # an enemy this close restricts fetching to nearby weapons with a healthy shield
FETCH_AHEAD, FETCH_PASSED = 8, 1.0  # skip a detour if the next few waypoints pass close to the weapon
FETCH_NEARER = 0.3              # the way must also come more than this much closer than the unit is now
FETCH_READ_DELAY = 0.2          # a fresh ammunition reading must be more than this many seconds past arrival
FETCH_READ = 3.0                # seconds waited over the weapon for a new read of what the unit holds

LyingArm = collections.namedtuple("LyingArm", "away index place rounds")


class Pickups:
    """The weapon walked up to, and the one fetched."""

    def fresh(self):
        self.takes = []                             # the note of each weapon walked to
        self.arms_barred = {}                       # a weapon no player may take: the rounds it was first read with
        self.fetches = []                           # records of planned fetches
        self.brim = {}                              # estimated capacity by weapon kind, from unsuccessful pickups
        Pickups.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.arm = None                             # the weapon walked to
        self.arms_left, self.arms_pushed = {}, {}   # until when one that lies about is left alone; the pushes at it
        self.fetch = None                           # the weapon gone for by a planned way
        self.fetched = set()                        # weapons tried since the last set back, except after a stale answer

    # ---- what lies about

    def lying_arms(self, u, mine):
        """The weapons that lie about with rounds, but those of the indices MINE: [LyingArm], the nearest first."""
        got, w = [], self.watcher
        for index, _, obj in w.objects(OBJECT_WEAPON_TYPES):
            raw = w.read_at(obj + WEAPON_ROUNDS, ROUND_COUNTS.size)
            at = w.read_at(obj + UNIT_CENTER, VECTOR3.size)
            if raw is None or at is None or not lies_free(w, obj) or index in mine:
                continue
            at = VECTOR3.unpack(at)
            rounds = sum(ROUND_COUNTS.unpack(raw)) or self.charge_of(obj) or 0
            if rounds > 0 and not self.barred(index, obj, rounds):
                got.append(LyingArm(flat(u, at), index, at, rounds))
        return sorted(got)

    def lying_weapon(self, index):
        """The address of the weapon INDEX, or None."""
        return next((obj for i, _, obj in self.watcher.objects(OBJECT_WEAPON_TYPES) if i == index), None)

    def barred(self, index, obj, rounds):
        """Skip kinds that fire nothing and weapons the game bars players from taking.
        Only the latter contribute to the report."""
        if weapon_kind(self.watcher, obj) in self.mute:
            return True
        if not weapon_barred(self.watcher, obj):
            return False
        self.arms_barred.setdefault(index, rounds)
        return True

    def charge_of(self, obj):
        """Return the remaining charge as rounds, or None if unavailable.
        Charge cannot transfer between weapons. Ignore a charged weapon that matches one the unit
        intends to keep, since the game may replace that one instead."""
        left, held, least = weapon_charge(self.watcher, obj), self.held_arms(), self.least_held()
        if not left or len(held) < 2:
            return left
        kinds = weapon_kinds(self.watcher, obj)
        return None if any(x is not least and x.get("kind") in kinds for x in held) else left

    def brimful(self, index):
        """Does weapon INDEX match a held weapon within BRIM_NEAR rounds of its estimated capacity?"""
        full = [x["kind"] for x in self.held_arms() if x.get("kind") is not None and
                rounds_of(x) >= self.brim.get(x["kind"], 1e9) - BRIM_NEAR]
        obj = self.lying_weapon(index) if full else None
        return obj is not None and any(k in full for k in weapon_kinds(self.watcher, obj))

    # ---- one near is walked up to

    def arm_wanted(self, second, r):
        """Return True when the unit can look for a weapon to pick up directly.
        Ammunition is low enough if the unit has at most ARMS_FEW rounds in all or at most
        ARMS_LEAST in any one weapon. A retreat or a planned walk to a weapon takes priority."""
        held = self.held_arms()
        if not self.fight_on or not held or r.get("unit center") is None or self.vital is None or not self.playing() or \
                self.retreat is not None or self.going_back(second):
            return False
        if self.fetch is not None and self.fetch.get("walk"):
            return False                        # (a planned way to one is walked to its end)
        if self.running() and self.current_way["runs"][self.current_way["at"]] and any(
                o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o) for o in self.enemies()):
            return False
        return all(x["index"] in self.with_rounds or self.empty(x) for x in held) and (
            sum(rounds_of(x) for x in held) <= ARMS_FEW or min(rounds_of(x) for x in held) <= ARMS_LEAST)

    def arm_near(self, second, u):
        """Return the LyingArm to walk to, or None if none qualifies.
        Keep the current target if it still qualifies. Otherwise choose the nearest one."""
        least = rounds_of(self.least_held())
        lying = [x for x in self.lying_arms(u, [x["index"] for x in self.held_arms()])
                 if x.rounds > least + ARMS_MORE and x.away <= ARMS_FAR and abs(x.place[2] - u[2]) <= WAY_HIGH and
                 self.arms_left.get(x.index, 0.0) <= second]
        same = [x for x in lying if self.arm is not None and x.index == self.arm["index"]]
        return (same or lying or [None])[0]

    def arm_step(self, view, pad, now, second, r):
        """Walk toward a nearby weapon, switch weapons or hold the action button to pick it up.
        Return True if one of these actions uses this step."""
        a, mine = self.arm, dict((x["index"], x) for x in self.held_arms())
        if a is not None and a["index"] in mine:
            a["note"]["taken"] = round(second, 1)
            self._row(second, "the weapon is taken: %s rounds" % rounds_of(mine[a["index"]]), r)
            a = self.arm = None
        found = self.arm_near(second, r["unit center"]) if self.arm_wanted(second, r) else None
        if found is None:
            self.arm = None
            return False
        away, index, at, rounds = found
        if a is None or a["index"] != index:
            # (its pushes go on from the last time it was gone for)
            note = {"run second": round(second, 1), "away": round(away, 2), "rounds": rounds,
                    "pushes": self.arms_pushed.get(index, 0), "holds": 0, "taken": None}
            if len(self.takes) < NOTES_KEPT:
                self.takes.append(note)
            a = self.arm = {"index": index, "note": note, "best": None, "vain": 0}
            self._row(second, "%d rounds left: to a weapon with %d that lies %.2f away" % (
                sum(rounds_of(x) for x in mine.values()), rounds, away), r)
        note = a["note"]
        if a["best"] is None or away < a["best"] - ARMS_PROGRESS:
            a["best"], a["vain"] = away, 0
        if note["pushes"] >= LEVEL_ARMS_PUSHES or note["holds"] >= ARMS_TRIES or a["vain"] >= ARMS_VAIN:
            self.arms_left[index] = second + ARMS_LET
            self.arms_pushed.pop(index, None)
            self.arm = None
            return False
        if away <= LEVEL_ARMS_AT:
            if not self.give_up_least(view, pad, now, second, r):
                note["holds"] += 1
                self.take_up(view, pad, now, second, r, "the level: the weapon taken up (the action button, %d reads)" %
                             LEVEL_ARMS_HOLD)
            return True
        note["pushes"] += 1
        a["vain"] += 1
        self.arms_pushed[index] = note["pushes"]
        self.walk_to(view, pad, now, second, r, at, "the level: to a weapon that lies {left} away ({reads})", off_way=True)
        return True

    def take_up(self, view, pad, now, second, r, words):
        """The action button held over a weapon."""
        self._push(view, pad, now, second, r, "take", [("press", ["x-button", "%dr" % LEVEL_ARMS_HOLD])], words, notes=2)

    # ---- one further off is fetched

    def fetch_step(self, view, pad, now, second, r):
        """A weapon with many more rounds fetched by a planned way: True while this has the unit."""
        if self.fetch is not None and self.fetch.get("walk"):
            return self.fetch_walk(view, pad, now, second, r)
        if not self.may_fetch(second, r):
            self.fetch = None
            return False
        return self.ask_fetch(second, r) if self.fetch is None else self.begin_fetch(second, r)

    def may_fetch(self, second, r):
        """Whether the unit is short of rounds, and free to go for a weapon."""
        held, k = self.held_arms(), self.current_way
        if self.planner is None or not self.fight_on or r.get("unit center") is None or self.vital is None or not held or \
                self.retreat is not None or self.going_back(second) or not self.playing() or self.search is not None or \
                self.arm is not None or sum(rounds_of(x) for x in held) > FETCH_UNDER:
            return False
        return k is None or "through" not in k and self.how(k, min(k["at"], len(k["places"]) - 1)) not in WAY_HOPS

    def fetch_choice(self, u):
        """The weapon to fetch: (distance, index, place, rounds), or None."""
        held, k, v = self.held_arms(), self.current_way, self.vital
        least = rounds_of(self.least_held())
        nearby_only = v["max shield"] > 0.0 and v["shield"] < LEVEL_SHIELD_FULL
        if any(o["distance"] <= FETCH_CALM for o in self.enemies()):
            # Either danger limits the detour. Together they rule it out.
            if nearby_only:
                return None
            nearby_only = True
        far = FETCH_BY if nearby_only else ARMS_FAR if self.running() else FETCH_FAR
        ahead = [] if k is None else k["places"][k["at"]:k["at"] + FETCH_AHEAD]
        for away, index, at, rounds in self.lying_arms(u, [x["index"] for x in held]):
            if away <= far and abs(at[2] - u[2]) <= FETCH_HIGH and index not in self.fetched and \
                    rounds >= least + (FETCH_BY_MORE if away <= FETCH_BY else FETCH_MORE) and \
                    not any(flat(q, at) < min(FETCH_PASSED, away - FETCH_NEARER) for q in ahead) and not self.brimful(index):
                return away, index, at, rounds
        return None

    def ask_fetch(self, second, r):
        """Chooses a weapon worth fetching and asks the planner for a way to it.
        Returns True if the request succeeds. The weapon counts as tried even if the request fails."""
        u = r["unit center"]
        found = self.fetch_choice(u)
        if found is None:
            return False
        away, index, at, rounds = found
        self.fetched.add(index)
        number = self.ask_way(u, at)
        if number is None:
            return False
        #   id, asked, from             the question to the planner, when it was asked and from where
        #                               "from" changes to the unit's position when the walk starts
        #   index, place, kinds         the weapon, where it lies, and the kinds of weapon it may be
        #   way, walk, came             the planner's places; that way as it is walked; and how far along it the unit came
        #   old                         the way that was walked before, for afterwards
        #   pushes, tries, there        the last steps to it, the presses over it, and since when the unit is there
        #   swapped, note               whether the other weapon was taken in hand first; the note in the report
        self.fetch = {"id": number, "asked": second, "index": index, "place": list(at), "tries": 0, "from": list(u), "note": {
            "run second": round(second, 1), "away": round(away, 2), "rounds": rounds,
            "had": sum(rounds_of(x) for x in self.held_arms()), "length": None, "taken": None, "ended": None}}
        return True

    def begin_fetch(self, second, r):
        """Check the planner's answer and start the walk to the weapon.
        Return True while waiting or when the walk starts. Return False if the route is missing,
        incomplete, too long or stale. A stale answer lets the unit try this weapon again."""
        f, note = self.fetch, self.fetch["note"]
        a = self.plan_reply(f["id"], f["asked"], second)
        if a is None:
            return True
        way = a.get("way")
        if way and self.stale(("weapon", f["index"]), f["from"], r):
            self.fetch = None
            self.fetched.discard(f["index"])
            return False
        longest = min(FETCH_RUN if self.running() else FETCH_LONG, max(FETCH_ROUND_LEAST, FETCH_ROUND * note["away"]))
        if not way or not a.get("whole") or (a.get("length") or 0.0) > longest:
            self.fetch = None
            return False
        note["length"] = a["length"]
        if len(self.fetches) < NOTES_KEPT:
            self.fetches.append(note)
        old = self.current_way
        self.current_way = self.planned_way(way, second, aim="a weapon")
        f.update(walk=self.current_way, way=[list(q[:4]) for q in way], old=old, came=0, pushes=0,
                 **{"from": list(r["unit center"])})
        self._row(second, "%d rounds left: a planned way to a weapon with %d, %.2f away: %d places, %.1f long" % (
            note["had"], note["rounds"], note["away"], len(way), a["length"]), r)
        return True

    def fetch_walk(self, view, pad, now, second, r):
        """Follow the planned route, close the remaining distance and try to take the weapon.
        Return True when the fetch uses this turn, including time spent waiting for a fresh
        ammunition reading. Return False when the fetch pauses or ends."""
        u, f, held = r["unit center"], self.fetch, self.held_arms()
        taken = any(x["index"] == f["index"] for x in held)
        if not taken and (self.retreat is not None or self.going_back(second)):
            return False
        if not taken and self.current_way is not None and self.current_way is not f["walk"]:
            self.fetch = None                   # (another way was begun meanwhile)
            return False
        if taken or second - f["asked"] > FETCH_MOST:
            self.current_way = None
            return self.end_fetch(second, r, "the weapon is taken" if taken else "the weapon was not come to in %g s" %
                                  FETCH_MOST, taken)
        if self.current_way is f["walk"]:
            f["came"] = max(f["came"], self.current_way["at"])
            if self.follow_way(view, pad, now, second, r):
                return True
            f["came"] = max(f["came"], min(f["walk"]["at"], len(f["way"])))
        total, away = sum(rounds_of(x) for x in held), flat(u, f["place"])
        if total >= f["note"]["had"] + FETCH_GAIN:
            return self.end_fetch(second, r, "its rounds are taken (%d now)" % total, True)
        if LEVEL_ARMS_AT < away <= WAY_JOIN and f["pushes"] < LEVEL_ARMS_PUSHES:
            f["pushes"] += 1
            self.walk_to(view, pad, now, second, r, f["place"],
                         "the level: the last steps to the weapon, {left} away ({reads})")
            return True
        if f.setdefault("there", second) >= self.vital["second"] - FETCH_READ_DELAY and second - f["there"] < FETCH_READ:
            return True                         # (its rounds may be taken already)
        return self.fetch_take(view, pad, now, second, r, away)

    def fetch_take(self, view, pad, now, second, r, away):
        """Try to pick up the weapon. First switch to the held weapon with the fewest rounds if needed.
        Return True when requesting a switch or pressing the action button. Return False when the
        weapon is gone, too far away or out of tries."""
        u, f, held = r["unit center"], self.fetch, self.held_arms()
        lies = [x for x in self.lying_arms(u, ()) if x.index == f["index"]]
        if away > 2.0 * LEVEL_ARMS_AT or f["tries"] >= ARMS_TRIES or not lies:
            if f["tries"] and lies:
                self.brim.update((x["kind"], rounds_of(x)) for x in held if x.get("kind") in f["kinds"])
            return self.end_fetch(second, r, "the weapon was %s" % (
                "not taken" if f["tries"] else "gone" if not lies else "not come to (%.2f from it)" % away))
        # A planned fetch allows one switch for the whole detour, independent of the normal switch delay.
        hand, least = self.in_hand(), self.least_held()
        if len(held) > 1 and hand is not None and hand is not least and not f.get("swapped"):
            f["swapped"] = True
            self.change_weapon(view, pad, now, second, r,
                               "the level: the other weapon in hand, to give it up (%d rounds)" % rounds_of(least))
            return True
        f["tries"] += 1
        obj, at = self.lying_weapon(f["index"]), lies[0].place
        f["kinds"] = weapon_kinds(self.watcher, obj) if obj else []
        same = [x["slot"] for x in held if x.get("kind") in f["kinds"]]
        f["note"].setdefault("presses", []).append({"run second": round(second, 1), "away": round(flat(u, at), 2),
                                                    "height": round(at[2] - u[2], 2), "slots of its kind": same})
        self.take_up(view, pad, now, second, r, "the level: the weapon fetched is taken up (the action button, %d reads, %.2f "
                     "from it and %.2f in height%s)" % (LEVEL_ARMS_HOLD, flat(u, at), at[2] - u[2],
                                                        ", of a kind held" if same else ""))
        return True

    @staticmethod
    def resume_way(fetch, old):
        """Build a way back from the fetch and along the unwalked part of the interrupted way."""
        # A retreat inserts steps into the existing way. A fetch replaces its walked part with the return trip.
        way = [fetch["from"] + ["walk"]] + fetch["way"]
        # Retrace the detour from the furthest recorded index back to its starting point, including skipped places.
        back = way[fetch["came"]::-1]
        at, return_steps = old["at"], len(back)
        hows = old.get("hows") or ["walk"] * len(old["places"])
        file_from = first_file_index(old)
        kept = dict(old, places=[q for *q, _ in back] + old["places"][at:], hows=[how for *_, how in back] + hows[at:],
                    runs=[False] * return_steps + old["runs"][at:], at=0, fails=0, backs=0, planned=True)
        kept["file from"] = return_steps + max(0, file_from - at)
        kept.update(way_marks(old, at, return_steps))
        # What was counted at the old way's places, by their old numbers, begins again.
        for key in ("chain", "leapt", "lit", "landed", "tried at", "tries", "stuck", "aims", "leaps",
                    "press back", "stay at", "through"):
            kept.pop(key, None)
        return kept

    def end_fetch(self, second, r, why, taken=False):
        """Finish the fetch and return False so the caller can continue.
        Resume the interrupted way if it still applies to the current wait."""
        f, self.fetch = self.fetch, None
        f["note"]["ended"] = why
        if taken:
            f["note"]["taken"] = round(second, 1)
        self._row(second, "the fetch of a weapon ends: %s" % why, r)
        old, (_, going_for) = f["old"], self.target or (None, None)
        if old is None or old["volume"] is not None and going_for != old["volume"]:
            return False                        # (there was none, or its wait has passed meanwhile)
        self.current_way = self.resume_way(f, old)
        return False
