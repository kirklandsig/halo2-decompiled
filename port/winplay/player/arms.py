"""Track the player's weapons, ammunition and heat, and issue reload and weapon-switch commands.

Charge counts as loaded rounds. A weapon previously seen with rounds is empty when they run out.
For a weapon never seen with rounds, infer that it is empty after ARMS_DRY counted misses in a row."""

import struct

from winplay.player.aim import AIM_FIRING_READS
from winplay.player.common import (
    LEVEL_ARMS_SWAP, LEVEL_FIGHT_NEAR, LEVEL_PULL_ROUNDS, TRIGGER_HELD)
from winplay.player.weapons import definition_field, weapon_charge, weapon_kind, weapon_trigger

UNIT_WEAPON_SLOT, UNIT_WEAPONS = 0x212, 0x218   # a unit's two hand slots (one char each), and its four weapons' handles
UNIT_GRENADES = 0x23e           # the grenades of each kind it holds (two chars)
WEAPON_ROUNDS = 0x22a           # where a weapon has its ROUND_COUNTS:
ROUND_COUNTS = struct.Struct("<2h")     # the rounds to spare, the rounds loaded
# While tracking by the look rule, release the trigger at HEAT_STOP of the overheat threshold
# or when the game shuts the weapon down. Both checks require a positive threshold and valid heat and status readings.
# Resume at HEAT_GO or below once the shutdown flag clears.
WEAPON_HEAT, WEAPON_STATUS_FLAGS, WEAPON_SHUT, DEFINITION_HEAT = 0x180, 0x16c, 2, 0x154
HEAT_STOP, HEAT_GO = 0.6, 0.25
MUTE_AFTER, MUTE_READS = 4.0, 20    # minimum elapsed seconds and firing reads with unchanged charge
ARMS_DRY = 10                   # counted misses before treating a weapon never seen with rounds as empty
ARMS_ROWS = 200                 # the reads of the weapons that the report keeps
# With spare rounds, normally reload below LOAD_PART of the largest observed load or when unloaded.
# Allow LOAD_TICKS per try. After LOADS tries, pause for LOAD_AGAIN seconds. Wait LOAD_QUIET seconds after a hit.
LOAD_PART, LOAD_TICKS, LOADS, LOAD_AGAIN, LOAD_QUIET = 0.5, 45, 3, 60.0, 2.0


def rounds_of(weapon):
    return weapon["loaded"] + weapon["spare"]


class Arms:
    """What is held, as last read: arms is {"slot": the one in hand, "held": [{"slot", "index", "loaded", "spare", "kind"}]}.
    A part of level.LevelAnswer. What self has that this file does not set comes from the rest of that class."""

    def fresh(self):
        self.arms, self.arms_rows = None, []        # the weapons held; the reads the report keeps
        self.grenades = None                        # the grenades held
        self.triggers = {}                          # a kind of weapon: what its trigger does while held
        self.with_rounds, self.most_loaded = set(), {}  # the weapons ever read with rounds; the most each was read loaded with
        self.weapon_at = {}                         # a weapon's index: its address
        self.overheat_threshold, self.cools = {}, set()  # the overheat threshold of each and those that cool now
        self.mute, self.tried = set(), None         # the kinds that fire nothing; the one in hand whose charge is watched
        self.swaps = 0                              # weapon switches requested
        self.reloads = 0                            # reloads confirmed by an increase in loaded rounds
        Arms.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.swapped_at = None                      # when a weapon switch was last requested
        self.loads = {}                             # the tries to load each

    # ---- what is read

    def read_arms(self, me, second):
        """Update self.arms from the unit at address ME and record changes at run second SECOND.
        Leave self.arms as None if the slots or handles cannot be read."""
        w, before, self.arms = self.watcher, self.arms, None
        slots, handles = w.read_at(me + UNIT_WEAPON_SLOT, 2), w.read_at(me + UNIT_WEAPONS, 16)
        if slots is None or handles is None:
            return
        slot, held = struct.unpack("<2b", slots)[0], []
        for k, handle in enumerate(struct.unpack("<4i", handles)):
            obj = w.object_address(handle) if handle != -1 else None
            rounds = w.read_at(obj + WEAPON_ROUNDS, ROUND_COUNTS.size) if obj else None
            if rounds is not None:
                held.append(self.held_weapon(k, handle & 0xffff, obj, ROUND_COUNTS.unpack(rounds), k == slot, second))
        self.arms = {"slot": slot, "held": held}
        counts = w.read_at(me + UNIT_GRENADES, 2)
        self.grenades = None if counts is None else sum(max(0, n) for n in struct.unpack("<2b", counts))
        if self.arms_changed(before) and len(self.arms_rows) < ARMS_ROWS:
            selected = next((i for i, weapon in enumerate(held) if weapon["slot"] == slot), -1)
            self.arms_rows.append([round(second, 1), selected, [[x["index"], x["loaded"], x["spare"]] for x in held]])

    def held_weapon(self, k, index, obj, rounds, in_hand, second):
        """Return the record of the weapon at OBJ in the unit's slot K. ROUNDS: (to spare, loaded).
        A charge counts as rounds that are loaded. Also keep what the reading shows: that it had rounds, the most it was
        loaded with, what its trigger does and whether its kind fires nothing."""
        (spare, loaded), kind = rounds, weapon_kind(self.watcher, obj)
        self.weapon_at[index] = obj
        if spare + loaded == 0:
            loaded = 0 if kind in self.mute else weapon_charge(self.watcher, obj) or 0
            if loaded and in_hand and self.fires_not(index, loaded, second):
                self.mute.add(kind)
                self._row(second, "the weapon in hand has fired nothing in %g s of the trigger: a blade or the like, no "
                                  "weapon to this player" % MUTE_AFTER, None)
                loaded = 0
        if spare + loaded > 0:
            self.with_rounds.add(index)
        self.most_loaded[index] = max(self.most_loaded.get(index, 0), loaded)
        if kind is not None and self.triggers.get(kind) is None:
            self.triggers[kind] = weapon_trigger(self.watcher, obj)
        return {"slot": k, "index": index, "loaded": loaded, "spare": spare, "kind": kind}

    def arms_changed(self, before):
        """Whether the report wants a row: other weapons, another in hand, more rounds than BEFORE, or now none (or some)."""
        if before is None:
            return True
        was, now = (sum(rounds_of(x) for x in a["held"]) for a in (before, self.arms))
        return now > was or (now == 0) != (was == 0) or before["slot"] != self.arms["slot"] or \
            [x["index"] for x in before["held"]] != [x["index"] for x in self.arms["held"]]

    def fires_not(self, index, charge, second):
        """Return True if the charge stays constant for MUTE_AFTER seconds and MUTE_READS firing reads.
        Restart the count when the weapon, charge or fight changes, or when there is no fight."""
        t, f = self.tried, self.fight
        reads = f["note"].get("aim", [0, 0, 0])[AIM_FIRING_READS] if f is not None else None
        if t is None or t["index"] != index or t["charge"] != charge or reads is None or t["fight"] is not f:
            self.tried = {"index": index, "charge": charge, "from": second, "fight": f, "reads": reads or 0}
            return False
        return second - t["from"] >= MUTE_AFTER and reads - t["reads"] >= MUTE_READS

    def held_arms(self):
        """The weapons held, as last read."""
        return self.arms["held"] if self.arms is not None else []

    def in_hand(self):
        """The held weapon in the unit's hand, or None."""
        return next((x for x in self.held_arms() if x["slot"] == self.arms["slot"]), None)

    def least_held(self):
        """The held weapon with the fewest rounds: the one given up for another."""
        return min(self.held_arms(), key=rounds_of, default=None)

    def empty(self, weapon):
        """Whether a held weapon has nothing left to fire."""
        if weapon["index"] in self.with_rounds:
            return rounds_of(weapon) <= 0
        return self.dry_by.get(weapon["index"], 0) >= ARMS_DRY

    def unarmed(self):
        """Whether the weapons were read and every one of them is empty."""
        return self.arms is not None and all(self.empty(x) for x in self.arms["held"])

    def hot(self):
        """Whether the weapon in hand has to cool before the trigger is held again."""
        hand, w = self.in_hand(), self.watcher
        obj = self.weapon_at.get(hand["index"]) if hand is not None else None
        if obj is None:
            return False
        index = hand["index"]
        if index not in self.overheat_threshold:
            self.overheat_threshold[index] = (definition_field(w, hand.get("kind"), DEFINITION_HEAT, "<f") or (0.0,))[0]
        heat, state = w.read_at(obj + WEAPON_HEAT, 4), w.read_at(obj + WEAPON_STATUS_FLAGS, 2)
        if not self.overheat_threshold[index] > 0.0 or heat is None or state is None:
            return False
        part = struct.unpack("<f", heat)[0] / self.overheat_threshold[index]
        if part >= HEAT_STOP or struct.unpack("<H", state)[0] & WEAPON_SHUT:
            self.cools.add(index)
        elif part <= HEAT_GO:
            self.cools.discard(index)
        return index in self.cools

    def few_loaded(self, weapon, most):
        """Return True if the largest load seen in this weapon is between one and MOST rounds, including charge."""
        index = weapon["index"]
        return index in self.with_rounds and 0 < self.most_loaded.get(index, 0) <= most

    def pulls(self, weapon):
        """Whether a held weapon is fired pull by pull: by its trigger's kind, or, where that is not read, by its magazine."""
        behavior = self.triggers.get(weapon.get("kind")) if weapon is not None else None
        if behavior is not None:
            return behavior != TRIGGER_HELD
        return weapon is not None and self.few_loaded(weapon, LEVEL_PULL_ROUNDS)

    # ---- the pushes

    def may_change(self, second):
        """Whether enough time has passed since the last request to change weapons."""
        return self.swapped_at is None or second - self.swapped_at >= LEVEL_ARMS_SWAP

    def change_weapon(self, view, pad, now, second, r, words, quick=False):
        """Request a switch to the other weapon.
        QUICK sends just the press and uses the shorter settling time. The runtime notes the press twice,
        down and up, hence notes=2. An ordinary switch adds a timed stick step."""
        self.swapped_at = second
        self.swaps += 1
        if quick:
            self._push(view, pad, now, second, r, "swap", [("press", ["y-button", "3r"])], words, notes=2, quick=True)
        else:
            self._push(view, pad, now, second, r, "swap",
                       [("press", ["y-button", "4t"]), ("stick", ["right", "0", "0"], "+20t")], words)

    def give_up_least(self, view, pad, now, second, r, words=None):
        """Request a switch to the weapon with the fewest rounds so it can be given up.
        Return True only when a switch is requested. Use the round count in the message unless WORDS is given."""
        hand, least = self.in_hand(), self.least_held()
        if hand is None or hand is least or not self.may_change(second):
            return False
        if words is None:
            words = "the level: the other weapon in hand, to give it up (%d rounds)" % rounds_of(least)
        self.change_weapon(view, pad, now, second, r, words)
        return True

    def may_load(self, second):
        """Allow reloading between fights, after the last hit has had time to settle and with no nearby enemy in sight.
        Wait for a retreat to reach its stand. On a running route, wait for a rest unless every weapon is unloaded."""
        held = self.held_arms()
        if not self.fight_on or self.vital is None or not held or self.fight is not None or not self.playing() or \
                self.retreat is not None and self.retreat["stand"] is None or \
                self.hit_at is not None and second - self.hit_at < LOAD_QUIET:
            return False
        if self.running() and not self.current_way.get("resting") and any(x["loaded"] > 0 for x in held):
            return False
        return not any(o["distance"] <= LEVEL_FIGHT_NEAR and self.in_sight(o) for o in self.enemies())

    def short_arms(self, second, part):
        """Return weapons with spare rounds that are unloaded or below PART of their largest observed load.
        Skip weapons still in a retry delay.
        Count successful reloads and clear completed or expired attempts."""
        short = []
        for x in self.held_arms():
            tries = self.loads.get(x["index"])
            if tries is not None:
                reloaded = x["loaded"] > tries["loaded"]
                if reloaded or second >= tries["until"] > 0.0:
                    self.reloads += reloaded
                    del self.loads[x["index"]]
                elif tries["until"] > 0.0:
                    continue
            if x["spare"] > 0 and x["loaded"] < max(1, part * self.most_loaded.get(x["index"], 1)):
                short.append(x)
        return short

    def load_step(self, view, pad, now, second, r, part=LOAD_PART):
        """Request a reload or switch to a weapon that needs one.
        Return True if either command goes out. A later increase in loaded rounds confirms a reload."""
        short = self.short_arms(second, part) if self.may_load(second) else []
        if not short:
            return False
        hand = self.in_hand()
        x = hand if hand in short else short[0]
        if x is not hand:
            if not self.may_change(second):
                return False
            self.change_weapon(view, pad, now, second, r, "the level: the other weapon in hand, to load it (%d rounds loaded, "
                                                          "%d to spare)" % (x["loaded"], x["spare"]))
            return True
        tries = self.loads.setdefault(x["index"], {"tries": 0, "loaded": x["loaded"], "until": 0.0})
        tries["tries"] += 1
        if tries["tries"] > LOADS:
            tries["until"] = second + LOAD_AGAIN
            return False
        self._push(view, pad, now, second, r, "load",
                   [("press", ["x-button", "3t"]), ("stick", ["right", "0", "0"], "+%dt" % LOAD_TICKS)],
                   "the level: the weapon in hand loaded (%d rounds in it, %d to spare)" % (x["loaded"], x["spare"]))
        return True
