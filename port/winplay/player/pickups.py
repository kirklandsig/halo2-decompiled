"""port/winplay/player/pickups.py: the weapons that lie about, for a unit that runs out of rounds.

One near on its floor is walked straight up to and taken (arm_step()), once the unit has next to no rounds. One further off
with many more is fetched by a planned way (fetch_step()): the way the unit was on is broken off and taken up again after."""

import struct

from winplay.geometry import flat
from winplay.memory import UNIT_CENTRE
from winplay.player.arms import WEAPON_ROUNDS, rounds_of
from winplay.player.common import (
    LEVEL_ARMS_AT, LEVEL_ARMS_HOLD, LEVEL_ARMS_PUSHES, LEVEL_FIGHT_RANGE, LEVEL_SHIELD_FULL, OBJECT_WEAPON_TYPES, PLAN_WAIT,
    WAY_HIGH, WAY_HOPS, WAY_JOIN)
from winplay.player.weapons import lies_free, weapon_barred, weapon_charge, weapon_kind, weapon_kinds

NOTES_KEPT = 60                 # the walks to a weapon that the report keeps, of each kind
# a unit with no more than FEW rounds in all, or LEAST in one of its weapons, looks for one near that has MORE than that one
ARMS_FEW, ARMS_LEAST, ARMS_MORE, ARMS_FAR = 40, 10, 8, 6.0
ARMS_VAIN = 4                   # so many pushes that came no nearer: a wall stands before it
ARMS_TRIES = 2                  # so often the button is held over it
ARMS_LET = 300.0                # then it is let be for so long
BRIM_NEAR = 10                  # a kind held with no more than so many rounds under its most needs none of its kind
# with no more than UNDER rounds in all, a weapon with MORE than the least one held is fetched, from so far and by a way no
# longer than LONG, or than RUN when the unit is on a way it runs; for so long at most
FETCH_UNDER, FETCH_MORE, FETCH_FAR, FETCH_LONG, FETCH_HIGH = 150, 60, 14.0, 22.0, 3.0
FETCH_RUN, FETCH_MOST = 9.0, 90.0
FETCH_GAIN = 20                 # so many more rounds than before: they are taken, though the weapon is not
FETCH_ROUND, FETCH_ROUND_LEAST = 3.0, 4.0   # a way so many times longer than the weapon is away, and no shorter than this,
                                            # leads round an edge to another floor
FETCH_BY, FETCH_BY_MORE = 4.0, 16   # one this near is fetched with the shield low too, and with so few rounds more
FETCH_CALM = 9.0                # with an enemy this near only one FETCH_BY is
FETCH_AHEAD, FETCH_PASSED = 8, 1.0  # one the way itself passes this near in its next places is gone for from there
FETCH_READ = 3.0                # seconds waited over the weapon for a new read of what the unit holds


class Pickups:
    """The weapon walked up to, and the one fetched."""

    def fresh(self):
        self.takes = []                             # the note of each weapon walked to
        self.arms_barred = {}                       # a weapon no player may take: the rounds it was first read with
        self.fetches = []                           # and of each gone for by a planned way
        self.brim = {}                              # the rounds a held kind had when one of its kind gave it none: its most
        Pickups.anew(self)

    def anew(self):
        """What is kept only until the level is set back."""
        self.arm = None                             # the weapon walked to
        self.arms_left, self.arms_pushed = {}, {}   # until when one that lies about is let be; the pushes at it
        self.fetch = None                           # the weapon gone for by a planned way
        self.fetched = set()                        # those gone for since the last set back

    # ---- what lies about

    def lying_arms(self, u, mine):
        """The weapons that lie about with rounds, but those of the indices MINE: [(distance, index, place, rounds)], the
        nearest first."""
        got, w = [], self.watcher
        for index, _, obj in w.objects(OBJECT_WEAPON_TYPES):
            raw, at = w.read_at(obj + WEAPON_ROUNDS, 4), w.read_at(obj + UNIT_CENTRE, 12)
            if raw is None or at is None or not lies_free(w, obj) or index in mine:
                continue
            at = struct.unpack("<3f", at)
            rounds = sum(struct.unpack("<2h", raw)) or self.charge_of(obj) or 0
            if rounds > 0 and not self.barred(index, obj, rounds):
                got.append((flat(u, at), index, at, rounds))
        return sorted(got)

    def lying_weapon(self, index):
        """The address of the weapon INDEX, or None."""
        return next((obj for i, _, obj in self.watcher.objects(OBJECT_WEAPON_TYPES) if i == index), None)

    def barred(self, index, obj, rounds):
        """Whether the weapon that lies free is no player's; it is counted for the report."""
        if weapon_kind(self.watcher, obj) in self.mute:
            return True
        if not weapon_barred(self.watcher, obj):
            return False
        self.arms_barred.setdefault(index, rounds)
        return True

    def charge_of(self, obj):
        """The charge of a weapon that lies free, as rounds. None too for one of a kind the unit has beside the weapon it
        would give up: the game changes it for that one alone, and a charge is not passed on as rounds are."""
        left, held, least = weapon_charge(self.watcher, obj), self.held_arms(), self.least_held()
        if not left or len(held) < 2:
            return left
        kinds = weapon_kinds(self.watcher, obj)
        return None if any(x is not least and x.get("kind") in kinds for x in held) else left

    def brimful(self, index):
        """Whether the weapon INDEX that lies about is of a kind held that has as many rounds as that kind can: it gives none
        then, and the game takes it for no other one either."""
        full = [x["kind"] for x in self.held_arms() if x.get("kind") is not None and
                rounds_of(x) >= self.brim.get(x["kind"], 1e9) - BRIM_NEAR]
        obj = self.lying_weapon(index) if full else None
        return obj is not None and any(k in full for k in weapon_kinds(self.watcher, obj))

    # ---- one near is walked up to

    def arm_wanted(self, second, r):
        """Whether the unit has next to no rounds, and nothing better to do than to take a weapon that lies near."""
        held = self.held_arms()
        if not self.fight_on or not held or r.get("unit centre") is None or self.vital is None or not self.playing() or \
                self.retreat is not None or self.going_back(second):
            return False
        if self.fetch is not None and self.fetch.get("walk"):
            return False                        # (a planned way to one is walked to its end)
        if self.running() and self.kept["runs"][self.kept["at"]] and any(
                o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o) for o in self.enemies()):
            return False
        return all(x["index"] in self.with_rounds or self.empty(x) for x in held) and (
            sum(rounds_of(x) for x in held) <= ARMS_FEW or min(rounds_of(x) for x in held) <= ARMS_LEAST)

    def arm_near(self, second, u):
        """The weapon to walk to: (distance, index, place, rounds), the one that is gone for before any other; None for none."""
        least = rounds_of(self.least_held())
        lying = [x for x in self.lying_arms(u, [x["index"] for x in self.held_arms()])
                 if x[3] > least + ARMS_MORE and x[0] <= ARMS_FAR and abs(x[2][2] - u[2]) <= WAY_HIGH and
                 self.arms_left.get(x[1], 0.0) <= second]
        same = [x for x in lying if self.arm is not None and x[1] == self.arm["index"]]
        return (same or lying or [None])[0]

    def arm_step(self, view, pad, now, second, r):
        """One push toward a weapon that lies near, or the action button held over it."""
        a, mine = self.arm, dict((x["index"], x) for x in self.held_arms())
        if a is not None and a["index"] in mine:
            a["note"]["taken"] = round(second, 1)
            self._row(second, "the weapon is taken: %s rounds" % rounds_of(mine[a["index"]]), r)
            a = self.arm = None
        found = self.arm_near(second, r["unit centre"]) if self.arm_wanted(second, r) else None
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
        if a["best"] is None or away < a["best"] - 0.1:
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
        self.walk_to(view, pad, now, second, r, at, "the level: to a weapon that lies {left} away ({reads})", retreat=a)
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
        held, k = self.held_arms(), self.kept
        if self.planner is None or not self.fight_on or r.get("unit centre") is None or self.vital is None or not held or \
                self.retreat is not None or self.going_back(second) or not self.playing() or self.search is not None or \
                self.arm is not None or sum(rounds_of(x) for x in held) > FETCH_UNDER:
            return False
        return k is None or "through" not in k and self.how(k, min(k["at"], len(k["places"]) - 1)) not in WAY_HOPS

    def fetch_choice(self, u):
        """The weapon to fetch: (distance, index, place, rounds), or None."""
        held, k, v = self.held_arms(), self.kept, self.vital
        least = rounds_of(self.least_held())
        hurt = v["max shield"] > 0.0 and v["shield"] < LEVEL_SHIELD_FULL
        if any(o["distance"] <= FETCH_CALM for o in self.enemies()):
            # (enemies the fight, whose turn comes first, has not begun with)
            if hurt:
                return None
            hurt = True
        far = FETCH_BY if hurt else ARMS_FAR if self.running() else FETCH_FAR
        ahead = [] if k is None else k["places"][k["at"]:k["at"] + FETCH_AHEAD]
        for away, index, at, rounds in self.lying_arms(u, [x["index"] for x in held]):
            if away <= far and abs(at[2] - u[2]) <= FETCH_HIGH and index not in self.fetched and \
                    rounds >= least + (FETCH_BY_MORE if away <= FETCH_BY else FETCH_MORE) and \
                    not any(flat(q, at) < min(FETCH_PASSED, away - 0.3) for q in ahead) and not self.brimful(index):
                return away, index, at, rounds
        return None

    def ask_fetch(self, second, r):
        """The planner is asked for the way to a weapon worth it; whether there is one."""
        u = r["unit centre"]
        found = self.fetch_choice(u)
        if found is None:
            return False
        away, index, at, rounds = found
        self.fetched.add(index)
        number = self.ask_way(u, at)
        if number is None:
            return False
        self.fetch = {"id": number, "asked": second, "index": index, "place": list(at), "tries": 0, "from": list(u), "note": {
            "run second": round(second, 1), "away": round(away, 2), "rounds": rounds,
            "had": sum(rounds_of(x) for x in self.held_arms()), "length": None, "taken": None, "ended": None}}
        return True

    def begin_fetch(self, second, r):
        """The planner's answer taken, and the way to the weapon begun. With no way, or a long one, it is let be."""
        f, note = self.fetch, self.fetch["note"]
        a = self.planner.answer(f["id"])
        if a is None:
            if second - f["asked"] < PLAN_WAIT and self.planner.problem is None:
                return True
            a = {}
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
        old = self.kept
        self.kept = self.planned_way(way, second, weapon=True)
        f.update(walk=self.kept, way=[list(q[:4]) for q in way], old=old, came=0, pushes=0, **{"from": list(r["unit centre"])})
        self._row(second, "%d rounds left: a planned way to a weapon with %d, %.2f away: %d places, %.1f long" % (
            note["had"], note["rounds"], note["away"], len(way), a["length"]), r)
        return True

    def fetch_walk(self, view, pad, now, second, r):
        """The planned way to the weapon walked, its last steps, and the button over it."""
        u, f, held = r["unit centre"], self.fetch, self.held_arms()
        taken = any(x["index"] == f["index"] for x in held)
        if not taken and (self.retreat is not None or self.going_back(second)):
            return False
        if not taken and self.kept is not None and self.kept is not f["walk"]:
            self.fetch = None                   # (another way was begun meanwhile)
            return False
        if taken or second - f["asked"] > FETCH_MOST:
            self.kept = None
            return self.end_fetch(second, r, "the weapon is taken" if taken else "the weapon was not come to in %g s" %
                                  FETCH_MOST, taken)
        if self.kept is f["walk"]:
            f["came"] = max(f["came"], self.kept["at"])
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
        if f.setdefault("there", second) >= self.vital["second"] - 0.2 and second - f["there"] < FETCH_READ:
            return True                         # (its rounds may be taken already)
        return self.fetch_take(view, pad, now, second, r, away)

    def fetch_take(self, view, pad, now, second, r, away):
        """Over the weapon: the held one with least in hand, then the action button."""
        u, f, held = r["unit centre"], self.fetch, self.held_arms()
        lies = [x for x in self.lying_arms(u, ()) if x[1] == f["index"]]
        if away > 2.0 * LEVEL_ARMS_AT or f["tries"] >= ARMS_TRIES or not lies:
            if f["tries"] and lies:
                self.brim.update((x["kind"], rounds_of(x)) for x in held if x.get("kind") in f["kinds"])
            return self.end_fetch(second, r, "the weapon was %s" % (
                "not taken" if f["tries"] else "gone" if not lies else "not come to (%.2f from it)" % away))
        hand, least = self.in_hand(), self.least_held()
        if len(held) > 1 and hand is not None and hand is not least and not f.get("swapped"):
            f["swapped"] = True
            self.change_weapon(view, pad, now, second, r,
                               "the level: the other weapon in hand, to give it up (%d rounds)" % rounds_of(least))
            return True
        f["tries"] += 1
        obj, at = self.lying_weapon(f["index"]), lies[0][2]
        f["kinds"] = weapon_kinds(self.watcher, obj) if obj else []
        same = [x["slot"] for x in held if x.get("kind") in f["kinds"]]
        f["note"].setdefault("presses", []).append({"run second": round(second, 1), "away": round(flat(u, at), 2),
                                                    "height": round(at[2] - u[2], 2), "slots of its kind": same})
        self.take_up(view, pad, now, second, r, "the level: the weapon fetched is taken up (the action button, %d reads, %.2f "
                     "from it and %.2f in height%s)" % (LEVEL_ARMS_HOLD, flat(u, at), at[2] - u[2],
                                                        ", of a kind held" if same else ""))
        return True

    def end_fetch(self, second, r, why, taken=False):
        """The fetch is over (always False: it has the unit no longer), and the way it broke off is taken up again, back by
        the places it was left by."""
        f, self.fetch = self.fetch, None
        f["note"]["ended"] = why
        if taken:
            f["note"]["taken"] = round(second, 1)
        self._row(second, "the fetch of a weapon ends: %s" % why, r)
        old = f["old"]
        if old is None or old["volume"] is not None and (self.target is None or self.target[1] != old["volume"]):
            return False                        # (there was none, or its wait has passed meanwhile)
        way = [f["from"] + ["walk"]] + f["way"]
        back = way[min(len(way) - 1, f["came"])::-1]
        at, n = old["at"], len(back)
        hows = old.get("hows") or ["walk"] * len(old["places"])
        file_from = old.get("file from", len(old["places"]) if old.get("planned") else 0)
        kept = dict(old, places=[q[:3] for q in back] + old["places"][at:], hows=[q[3] for q in back] + hows[at:],
                    runs=[False] * n + old["runs"][at:], at=0, fails=0, backs=0, planned=True)
        kept["file from"] = n + max(0, file_from - at)
        if old.get("rests"):
            kept["rests"] = set(j - at + n for j in old["rests"] if j >= at)
        for key in ("chain", "leapt", "tried at", "tries", "stuck", "aims", "leaps", "through"):
            kept.pop(key, None)
        self.kept = kept
        return False
