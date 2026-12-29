"""Test how the level answer uses the weapons it holds and decides when to pick up another.

Start with armed_run() for weapon changes, close combat and nearby pickups. The next checks cover
who holds a weapon, overheating and trigger behavior. charge_run() supplies weapons that use a charge.
fetch_run() supplies a route planner for tests of detours, pickups and plans that arrive late.

planner_request, planner_wait and level_plan_stale check how player/plans.py requests routes and handles
the planner's answers. planner_wait uses a pending request for a route to a volume."""

import struct
import types

from winplay import geometry, image, memory
from winplay.player import aim, arms, common, level, pickups, plans, riding, weapons
from winplay.tests.support import change, check, put_back
from winplay.tests.worlds import level_report_text, stand_in_ways
from winplay.tests.level_worlds import still_answer, with_planner
from winplay.tests.fight_worlds import (
    FAR, LOOSE_WEAPON_FLAGS, LOOSE_WEAPON_INDEX, ArmsWatcher, ArmsWorld, fire_world_run, quiet_answer)


def armed_run(kind=ArmsWorld, foe=None, **kw):
    """A walk with the weapons and rounds given, past an enemy at FOE (the usual one's place when None): the world, the level
    answer, what is told of the unit's strength and weapons."""
    if foe is not None:
        kw["foe"] = foe
    w, lv = fire_world_run(watcher=ArmsWatcher, kind=kind, foe_until=1e9, fight=True, **kw)
    return w, lv, lv.summary()["vitality"]


@check
def level_arms():
    """The weapons the unit holds, read with their rounds: an empty one in hand is changed for the other; an enemy at touching
    distance is struck; with every weapon empty the unit walks up to the enemy and strikes it; the report says each. One that
    the blows do not tell on is struck once a fight, then the trigger is held."""
    hurt = dict(shield=0.05, body=0.02)
    one_empty, _, switch_summary = armed_run(**hurt)
    assert one_empty.fire_lines and one_empty.fire_lines == {
        line for line, button in one_empty.buttons.items() if button == "right-trigger"}
    assert one_empty.rounds_for(LOOSE_WEAPON_INDEX) is None
    assert one_empty.foe_gone is not None and one_empty.deaths == 0 and switch_summary["arms"]["swaps"] >= 1 and \
        one_empty.slot == 1 and one_empty.passed_waits() == [9, 12], (
            one_empty.foe_gone, one_empty.deaths, switch_summary["arms"], switch_summary["fights"], one_empty.passed)

    all_empty, empty_answer, empty_summary = armed_run(rounds=((3, 0), (4, 0)), **hurt)
    charges = sum(f["charges"] for f in empty_summary["fights"])
    assert all_empty.foe_gone is not None and all_empty.melee_hits >= 2 and charges >= 1 and \
        all_empty.passed_waits() == [9, 12], (
            all_empty.foe_gone, all_empty.melee_hits, empty_summary["fights"], all_empty.passed)
    assert any("a blow at an enemy" in r["what"] for r in empty_answer.rows), "no blow with an empty weapon"
    text = level_report_text(empty_answer.summary(), empty_answer.rows)
    assert "the weapons held" in text and "blows" in text, text

    close_enemy = dict(foe=(0.8, 0.5, 1.0), foe_shield=0.0, rounds=((200, 0), (0, 0)))
    beside, beside_answer, _ = armed_run(**close_enemy, **hurt)
    _, (loaded, _) = beside.held_weapons[0]
    assert beside.foe_gone is not None and beside.melee_hits >= 1 and loaded < 200 and \
        any("a blow and a burst at an enemy" in r["what"] for r in beside_answer.rows), (
            beside.foe_gone, beside.melee_hits, beside.held_weapons)

    unhurt, _, unhurt_summary = armed_run(tells=False, **close_enemy, **hurt)
    fights = unhurt_summary["fights"]
    assert unhurt.foe_gone is not None and fights and max(f["blows"] for f in fights) <= 1 and \
        sum(f["bursts"] for f in fights) >= 2, (unhurt.foe_gone, unhurt.melee_hits, fights)
    return "the enemy gone at %.0f s; no rounds: %d blows after %d pushes up to it" % (
        one_empty.foe_gone, all_empty.melee_hits, charges)


@check
def level_arms_near():
    """With next to no rounds and no enemy near the unit goes to a weapon that lies near its walk and takes it, also for one
    weapon with few rounds beside one with many. One it cannot take is let be, and one in another unit's keeping, in no hand,
    neither gone to nor pressed over."""
    lying = lambda: [[2.0, 4.5, 1.0], [30, 90]]
    w, lv, s = armed_run(rounds=((0, 2), (1, 0)), foe=FAR, lying=lying())
    gone_to = s["arms"]["weapons gone to"]
    assert gone_to and gone_to[0]["taken"] and w.lying is None and w.passed_waits() == [9, 12], (gone_to, w.passed)
    text = level_report_text(lv.summary(), lv.rows)
    assert "a weapon gone to at" in text and "taken at" in text, text
    few_rounds, some = [armed_run(rounds=((left, 2), (90, 0)), foe=FAR, lying=lying())[0] for left in (0, 20)]
    assert few_rounds.lying is None and sorted(x[0] for x in few_rounds.held_weapons) == [11, LOOSE_WEAPON_INDEX] and \
        some.lying is not None, (few_rounds.held_weapons, some.held_weapons)

    class FixedWorld(ArmsWorld):
        """A weapon no hold of the action button takes."""

        def read(self):
            keep = self.lying
            ArmsWorld.read(self)
            if self.lying is None:
                self.lying, self.held_weapons[self.slot] = keep, [10 + self.slot, [0, 0]]
    fixed, _, fixed_summary = armed_run(FixedWorld, FAR, rounds=((0, 2), (1, 0)), lying=lying())
    tried = fixed_summary["arms"]["weapons gone to"]
    assert len(tried) == 1 and tried[0]["taken"] is None and tried[0]["holds"] == pickups.ARMS_TRIES and \
        fixed.passed_waits() == [9, 12], (tried, fixed.passed)
    kept, kept_answer, kept_summary = armed_run(rounds=((0, 2), (1, 0)), foe=FAR, lying=lying(), kept=True)
    assert not kept_summary["arms"]["weapons gone to"] and kept.lying and not kept_answer.lying_arms(kept.unit(), ()) and \
        kept.passed_waits() == [9, 12], (kept_answer.takes, kept.passed)
    return "one %.1f away taken in %d pushes" % (gone_to[0]["away"], gone_to[0]["pushes"])


@check
def weapon_held_by():
    """A weapon that a machine or a crate holds is the player's to take, one that a unit or a vehicle holds is not. What holds
    it is known by its type, read through the object headers: 12 bytes an element, its type the fourth."""
    holder = 0x120063
    reads = {common.OBJECT_PARENT: struct.pack("<i", holder), weapons.ITEM_FLAGS: struct.pack("<I", LOOSE_WEAPON_FLAGS)}
    assert (riding.OBJECT_BIPED, riding.OBJECT_VEHICLE, common.OBJECT_MACHINE, weapons.OBJECT_CRATE) == (0, 1, 7, 11)
    for kind, free in ((riding.OBJECT_BIPED, False), (riding.OBJECT_VEHICLE, False),
                       (common.OBJECT_MACHINE, True), (weapons.OBJECT_CRATE, True), (None, False)):
        watcher = types.SimpleNamespace(read_at=lambda address, size: reads[address],
                                        object_type=lambda handle: kind if handle == holder else 99)
        assert weapons.lies_free(watcher, 0) == free, kind
    w, cells = object.__new__(memory.Watcher), {0x500000: 0x600000, 0x600044: 0x700000}
    w.addresses, w.base, w.mem = {memory.OBJECT_HEADERS: 0x500000}, image.IMAGE_BASE, 1
    w._read = lambda mem, address, size: struct.pack("<I", cells[address]) if address in cells else \
        bytes([weapons.OBJECT_CRATE]) if (address, size) == (0x700000 + 12 * 0x63 + 3, 1) else None
    assert w.object_type(holder) == weapons.OBJECT_CRATE and w.object_type(holder + 1) is None and w.object_type(-1) is None


@check
def weapon_heat():
    """Check when a weapon needs to cool. It counts as hot at HEAT_STOP of its overheat threshold or when the game
    shuts it down. It stops counting as hot at HEAT_GO or below once the game clears the shutdown flag.
    A weapon with no overheat threshold never counts as hot."""
    lv = quiet_answer()
    lv.arms = {"slot": 0, "held": [{"slot": 0, "index": 10, "loaded": 50, "spare": 0, "kind": 0x770010}]}
    lv.weapon_at, lv.overheat_threshold, lv.cools = {10: 0x1000}, {}, set()
    now, most = {}, 2.0
    lv.watcher = types.SimpleNamespace(mem=1, read_at=lambda address, size: now.get(address),
                                       record=lambda group, handle: 0x8000 if handle == 0x770010 else None)
    assert arms.WEAPON_SHUT == 2
    for part, shut, hot in ((0.0, 0, False), (0.5, 0, False), (0.62, 0, True), (0.4, 0, True), (0.2, 0, False), (0.4, 0, False),
                            (0.3, arms.WEAPON_SHUT, True), (0.1, arms.WEAPON_SHUT, True), (0.1, 0, False)):
        now.update({0x8000 + arms.DEFINITION_HEAT: struct.pack("<f", most), 0x1000 + arms.WEAPON_HEAT: struct.pack("<f", most * part),
                    0x1000 + arms.WEAPON_STATUS_FLAGS: struct.pack("<H", shut)})
        assert lv.hot() is hot, (part, shut)
    lv.overheat_threshold = {10: 0.0}
    assert not lv.hot()


@check
def level_trigger_kind():
    """What a weapon's trigger does while it is held is read from its definition: one that fires on is held whatever its
    magazine, one that fires a shot a pull, or tells a press from a hold, is pulled time after time; where the trigger is
    not read the magazine says it."""
    class Kinds:
        mem = True
        # {a weapon: what its first trigger does while held, None for a weapon without a trigger}. The key is the weapon's
        # address and its definition's handle at once. read_at() gives the handle at the weapon's address, the definition's
        # triggers and the first trigger's behavior.
        triggers = {0x10: common.TRIGGER_HELD, 0x20: 1, 0x30: 2, 0x40: None}

        def record(self, step, handle):
            return 0x100000 + 0x1000 * (handle & 0xff)

        def read_at(self, address, size):
            if address < 0x1000:
                return struct.pack("<i", address)
            kind, at = (address - 0x100000) >> 12, address & 0xfff
            if at == weapons.DEFINITION_TRIGGERS and size == 8:
                return struct.pack("<iI", 0, 0) if self.triggers[kind] is None else struct.pack("<iI", 1, address - at + 0x800)
            assert at == 0x800 + weapons.TRIGGER_BEHAVIOR and size == 2, (hex(address), size)
            return struct.pack("<h", self.triggers[kind])
    watcher = Kinds()
    handles = tuple(watcher.triggers)
    got = [weapons.weapon_trigger(watcher, k) for k in handles]
    assert got == [0, 1, 2, None], got
    lv = quiet_answer()
    lv.with_rounds, lv.most_loaded, lv.triggers = {1, 2}, {1: 30, 2: 80}, dict(zip(handles, got))
    pulls = [[lv.pulls({"index": i, "kind": k}) for k in handles] for i in (1, 2)]
    assert pulls == [[False, True, True, True], [False, True, True, False]] and not lv.pulls(None), pulls
    # Without a trigger reading, the two decisions use the same load history but different limits.
    lv.with_rounds = {1, 2, 3, 4, 5, 6}
    lv.most_loaded = {1: 0, 2: 8, 3: 9, 4: 40, 5: 41, 7: 1}
    assert [i for i in range(1, 8) if lv.pulls({"index": i})] == [2, 3, 4]
    assert [i for i in range(1, 8) if lv.bursting({"index": i})] == [2]
    return "held for one kind of three, pulled for two, and by the magazine where it is not told"


OTHER_FLAG = 2  # An unrelated definition flag must leave the pickup decision to BARRED.


class ChargeWatcher(ArmsWatcher):
    """ArmsWatcher whose lying weapon (12) has a charge: its loaded rounds stand for it. MAGAZINES: how many its definition
    has; SAME: the held weapon of its kind; LIKE: the kind its definition names; FLAGS: its definition's."""
    HANDLE, HELD = 0x000c0012, {10: 0x000e0014, 11: 0x000d0010}     # its kind, and those of the held ones
    ITS, OTHER = 0x7000000, 0x7001000                               # where its definition is, and that of any other kind
    magazines, same, like, flags = 0, None, -1, 0

    def record(self, step, handle):
        assert step == "!" and handle in (self.HANDLE, *self.HELD.values()), (step, handle)
        return self.ITS if handle == self.HANDLE else self.OTHER

    def definition(self, address):
        """What a definition holds at an address, or None."""
        its = address < self.OTHER
        at = address - (self.ITS if its else self.OTHER)
        if at == weapons.DEFINITION_MAGAZINES:
            return struct.pack("<i", self.magazines if its else 1)
        if at == weapons.DEFINITION_TRIGGERS:
            return struct.pack("<iI", 0, 0)
        if at == weapons.DEFINITION_FLAGS:
            return struct.pack("<I", self.flags if its else 1)
        if at == weapons.DEFINITION_LIKE:
            return struct.pack("<i", self.like if its else -1)
        return None

    def read_at(self, address, size):
        w = self.world
        idx, at = self.split_address(address)
        known = self.definition(address) if self.ITS <= address < self.OTHER + 0x1000 else None
        if known is not None:
            return known
        left = w.rounds_for(idx)
        if idx == LOOSE_WEAPON_INDEX and left is not None:
            if at == 0:
                return struct.pack("<i", self.HANDLE)
            if at == arms.WEAPON_ROUNDS:
                return struct.pack("<2h", 0, 0)
            if at == weapons.WEAPON_USED:
                return struct.pack("<f", 1.0 - sum(left) / weapons.CHARGE_ROUNDS)
        if idx in self.HELD:
            if at == 0:
                return struct.pack("<i", self.HANDLE if idx == self.same else self.HELD[idx])
            if at == weapons.WEAPON_USED:
                return struct.pack("<f", 0.0)
        return ArmsWatcher.read_at(self, address, size)


def charge_run(left=60, foe=FAR, **weapon):
    """Run a unit low on ammunition past a weapon whose remaining charge equals LEFT rounds.
    The keyword arguments set attributes on a subclass of ChargeWatcher.
    Return the world, the level answer and the list of weapons the unit approaches."""
    watcher = type("OneCharge", (ChargeWatcher,), {"flags": OTHER_FLAG, **weapon})
    w, lv = fire_world_run(watcher=watcher, kind=ArmsWorld, foe_until=1e9, fight=True, lying=[[2.0, 4.5, 1.0], [left, 0]],
                           rounds=((2, 0), (1, 0)), foe=foe)
    return w, lv, lv.summary()["vitality"]["arms"]["weapons gone to"]


@check
def level_charge():
    """Check that a unit low on ammunition picks up a nearby weapon whose charge counts as rounds.
    The weapon has no magazine or ordinary rounds. The unit leaves a weapon with an empty magazine
    and one with no charge. Check separately that zero loaded and spare rounds mean empty and that
    one loaded round is enough to fire."""
    for weapon in ({"magazines": 1}, {"left": 0}):      # (an empty weapon with a magazine, and one with no charge left)
        w, _, approached = charge_run(**weapon)
        assert not approached and w.lying is not None, (weapon, approached)
    w, lv, approached = charge_run()
    assert approached and approached[0]["taken"] and approached[0]["rounds"] == 60 and w.lying is None and \
        w.passed_waits() == [9, 12] and \
        any(x["index"] == LOOSE_WEAPON_INDEX and x["loaded"] == 60 for x in lv.arms["held"]), (
            approached, w.passed, lv.arms)
    watcher = lv.watcher
    address = watcher.object_address(LOOSE_WEAPON_INDEX)
    assert watcher.definition(watcher.ITS + 1) is None and watcher.definition(watcher.OTHER + 1) is None
    assert watcher.read_at(address + arms.WEAPON_ROUNDS, 4) == struct.pack("<2h", 0, 0)
    assert weapons.weapon_charge(watcher, address) == 60
    weapon = {"index": LOOSE_WEAPON_INDEX, "loaded": 0, "spare": 0, "slot": 0}
    assert lv.empty(weapon) and not lv.empty(dict(weapon, loaded=1))
    return "3 quarters of a charge counted as %d rounds and taken at %.0f s; one with a magazine and no round and one used up " \
        "left" % (approached[0]["rounds"], approached[0]["taken"])


@check
def level_charge_kinds():
    """Check which weapons the unit picks up when it already carries one of the same kind.
    The unit skips a charged weapon that matches one it intends to keep. It can approach one that
    matches the weapon it intends to give up. Test both a direct match and a match through the other
    kind named in the weapon definition. The unit skips and counts weapons no player may take."""
    for beside, given_up in (({"same": 10}, {"same": 11}),
                             ({"like": ChargeWatcher.HELD[10]}, {"like": ChargeWatcher.HELD[11]})):
        w, _, approached = charge_run(**beside)
        assert not approached and w.lying is not None and w.passed_waits() == [9, 12], (beside, approached, w.passed)
        _, _, approached = charge_run(**given_up)
        assert approached and approached[0]["taken"], (given_up, approached)
    barred, barred_answer, approached = charge_run(flags=weapons.BARRED | OTHER_FLAG)
    _, allowed_answer, _ = charge_run()
    left = [lv.summary()["vitality"]["arms"]["weapons no player may take"] for lv in (barred_answer, allowed_answer)]
    assert not approached and barred.lying is not None and left == [[60], []] and \
        barred.passed_waits() == [9, 12], (approached, left, barred.passed)
    return "one of a kind held already, by its own or its definition's word, and one no player may take left"


@check
def level_charge_blade():
    """A weapon with a charge that fires nothing, a blade: its charge is the same after a while of the trigger. It counts as
    without rounds from then on, and the unit skips its kind when looking for ammunition."""
    _, lv, _ = charge_run()
    told = []
    # Try a firing weapon, an idle weapon and a blade with the trigger held.
    for used_per_look, reads_per_look in ((6, 10), (0, 0), (0, 10)):
        lv.mute, lv.tried, lv.fight = set(), None, {"note": {"aim": [0, 0, 0]}}
        for k in range(8):
            lv.fight["note"]["aim"][aim.AIM_FIRING_READS] += reads_per_look
            told.append(lv.fires_not(LOOSE_WEAPON_INDEX, 60 - k * used_per_look, 700.0 + k))
        lv.fight = None
    assert told == [False] * 20 + [True] * 4, told
    address = lv.watcher.object_address(LOOSE_WEAPON_INDEX)
    kind = weapons.weapon_kind(lv.watcher, address)
    lv.mute = {kind}
    assert kind == ChargeWatcher.HANDLE and lv.barred(LOOSE_WEAPON_INDEX, address, 60)
    return "known by its charge after 4 looks with the trigger held"


@check
def planner_request():
    """Check the question that ask_way() puts to the planner. It keeps the "on" entry of box_carriers_asked(), but its own two
    places count. It names only the newest HELD_TOLD places that held the unit. An "avoid" of the caller's replaces its own."""
    lv = still_answer()
    lv.planner = types.SimpleNamespace(ask=lambda request: request)
    lv.box_carriers_asked = lambda u: {"on": [1, 2], "from": None}
    lv.edge_holes = lambda: []
    lv.plan_held = list(range(plans.HELD_TOLD + 1))
    answer = lv.ask_way((0, 1, 2), (3, 4, 5), avoid=[(2, 1, 1)])
    assert answer == {"on": [1, 2], "from": [0, 1, 2], "to": [3, 4, 5],
                      "blocked": lv.plan_held[1:], "avoid": [(2, 1, 1)]}, answer


@check
def planner_wait():
    """Wait up to the deadline, stop on failure, and accept a ready answer even at the deadline."""
    lv = still_answer()
    lv.planner = types.SimpleNamespace(answer=lambda number: None, problem=None)
    end = 1.0 + common.PLAN_WAIT
    note = {"volume": 1}
    pending = {"asked": 1.0, "note": note, "key": (0, 1), "to": None}
    lv.planned = dict(pending, id=7)
    assert lv.take_plan(end - 0.1, {}) is None and lv.planned
    assert lv.take_plan(end, {}) is False and lv.planned is None
    assert note["why"] == "no answer in %g s" % common.PLAN_WAIT
    lv.planner.problem = "stopped"
    lv.planned = dict(pending, id=8)
    assert lv.take_plan(2.0, {}) is False and note["why"] == "stopped"
    lv.planner.answer = lambda number: {"why": "way blocked"}
    lv.planned = dict(pending, id=9)
    assert lv.take_plan(end, {}) is False and note["why"] == "way blocked"


@check
def blade_weapon_switch():
    """Check that the player asks for a switch to the weapon with the fewest rounds before it asks to take up a blade, and
    what it says at each switch. Where a switch would be too soon or there is no other weapon, it asks for the blade at
    once. (Only what it asks for is checked: nothing here changes the weapon in hand.)"""
    lv = still_answer()
    full = {"slot": 0, "loaded": 7, "spare": 3}
    low = {"slot": 1, "loaded": 2, "spare": 0}
    lv.arms = {"slot": 0, "held": [full, low]}
    lv.cut = {"goes": {}, "note": {"blades": 0}, "walk": None, "asked": None}
    messages = []
    lv._push = lambda *args, **kw: messages.append(args[-1])
    lv.take_up = lambda *args: messages.append("pickup")
    here = [0.0, 0.0, 0.0]
    push = (None, None, 0.0, 1.0, {"unit center": here})
    blade = ({"object": 3}, [(0.0, 4, here)])
    assert lv.fetch_blade(*push, *blade)
    assert messages == ["the level: the other weapon in hand, to give it up for a blade"]
    assert lv.fetch_blade(*push, *blade) and messages[-1] == "pickup"  # too soon to switch again
    lv.swapped_at = None
    assert lv.give_up_least(*push) and messages[-1] == "the level: the other weapon in hand, to give it up (2 rounds)"
    lv.swapped_at = None
    lv.arms["held"] = [full]
    assert lv.fetch_blade(*push, *blade) and messages[-1] == "pickup"
    assert lv.cut["note"]["blades"] == 2 and lv.swaps == 2


@check
def pickup_wait():
    """On timeout a weapon detour ends, while a blade approach can ask again."""
    lv = still_answer()
    requests = []

    def ask(request):
        """Keep each retry so the check can see whether the planner may return a partial route."""
        requests.append(request)
        return 8

    lv.planner = types.SimpleNamespace(answer=lambda number: None, problem=None, ask=ask)
    end = 1.0 + common.PLAN_WAIT
    lv.fetch = {"id": 7, "asked": 1.0, "note": {"away": 5.0}}
    assert lv.begin_fetch(end - 0.1, {}) and lv.fetch
    assert not lv.begin_fetch(end, {}) and lv.fetch is None
    lv.cut = {"goes": {}, "walk": None, "asked": 7, "asked at": 1.0}
    for second, pending in ((end - 0.1, 7), (end, 8)):
        assert lv.cut_walk(None, None, 0.0, second, {"unit center": [0, 0, 0]}, 12, [20, 0, 0], 1.0, "a blade")
        assert lv.cut["asked"] == pending, lv.cut
    assert len(requests) == 1 and requests[0]["near"] is True, requests

    # A route ending two units short is usable for the hanging target, too short for the pickup.
    lv.planner.answer = lambda number: {"way": [[18, 0, 0, "walk"]], "whole": False, "left": 2.0}
    lv.follow_way = lambda *push: True
    for key, accepted in ((12, False), ("thing", True)):
        lv.cut = {"goes": {}, "walk": None, "asked": None}
        for second in (1.0, 2.0):
            assert lv.cut_walk(None, None, 0.0, second, {"unit center": [0, 0, 0]}, key, [20, 0, 0], 1.0, "goal")
        assert requests[-1]["near"] is True and (lv.cut["walk"] is not None) == accepted, lv.cut


class PlannerStub:
    """A planner that answers each request at once: a way whose reported length is ROUND times the flat distance, or none."""
    problem = None

    def __init__(self, whole=True):
        self.whole, self.requests, self.round = whole, [], 1.0

    def ask(self, request):
        self.requests.append(request)
        return len(self.requests)

    def answer(self, number):
        q = self.requests[number - 1]
        if "to" not in q or not self.whole:
            return {"id": number, "whole": False, "way": None, "why": "no way", "seconds": 0.1}
        u, to = q["from"], q["to"]
        way = [[u[0] + (to[0] - u[0]) * k / 4.0, u[1] + (to[1] - u[1]) * k / 4.0, u[2], "walk"] for k in (1, 2, 3)]
        return {"id": number, "whole": True, "length": self.round * geometry.flat(u, to), "left": 0.0, "seconds": 0.1,
                "way": way + [[to[0], to[1] - 0.3, to[2], "walk"]]}


def fetch_run(whole=True, rounds=((40, 60), (0, 0)), lying=(60, 120), kind=ArmsWorld, **kw):
    """A walk with a weapon of LYING rounds at (2, 9), off the way, and a planner that finds a way there or, with WHOLE off,
    none: the ways asked for, the world, the level answer and the weapons fetched."""
    stub = PlannerStub(whole)
    w, lv = with_planner(stub, lambda: fire_world_run(
        watcher=ArmsWatcher, kind=kind, foe_until=1e9, fight=True, foe=(40.0, 40.0, 1.0),
        rounds=rounds, lying=[[2.0, 9.0, 1.0], list(lying)], **kw))
    return [q for q in stub.requests if "to" in q], w, lv, lv.summary()["vitality"]["arms"]["weapons fetched"]


def place(x, y):
    """The unit's read at (X, Y)."""
    return {"unit center": [x, y, 1.0], "direction": [1.0, 0.0, 0.0]}


class BesideAWeapon:
    """A unit south of the weapon at (2, 9), at the end of a walk on which there was no way to it."""

    def __init__(self):
        _, self.world, self.answer, _ = fetch_run(whole=False)

    def record_push_kinds(self):
        """Return a list that collects each requested push kind without sending gamepad commands."""
        kinds = []
        self.answer._push = lambda view, pad, now, second, reading, kind, *more, **named: kinds.append(kind)
        return kinds

    def asks(self, y, shield=1.0, current_way=None):
        """Count requests for a way to the weapon from (2, Y) while following CURRENT_WAY, with no prior fetch."""
        lv = self.answer
        lv.fetch, lv.fetched, lv.current_way = None, set(), current_way
        lv.vital = dict(lv.vital, shield=shield)
        before = len(lv.planner.requests)
        lv.fetch_step(None, None, 0.0, 500.0, place(2.0, y))
        return len(lv.planner.requests) - before


@check
def level_fetch():
    """A weapon with many more rounds that lies further off is fetched by a planned way while the unit still has some. None is
    with rounds enough, for a weapon with few, or with no way to it, which is asked for once. The rows say that the way
    leads to a weapon."""
    asked, w, lv, got = fetch_run()
    assert len(asked) == 1 and asked[0]["to"][:2] == [2.0, 9.0] and got[0]["taken"] and w.lying is None and \
        sorted(x[0] for x in w.held_weapons) == [10, LOOSE_WEAPON_INDEX] and w.passed_waits() == [9, 12], (
            asked, got, w.held_weapons, w.passed)
    text = level_report_text(lv.summary(), lv.rows)
    assert "a weapon with 180 rounds" in text and "; the button held 0." in text and "the weapon is taken, at" in text, text
    told = "\n".join(q["what"] for q in lv.rows)
    assert "the way to a weapon, place" in told and "way to an enemy" not in told, told
    assert not fetch_run(rounds=((40, 60), (60, 30)))[0] and not fetch_run(lying=(20, 20))[0]
    asked2, w2, _, got2 = fetch_run(whole=False)
    assert len(asked2) == 1 and not got2 and w2.lying and w2.passed_waits() == [9, 12], (asked2, got2, w2.passed)
    return "one %.1f away with %d rounds taken at %.0f s of a walk begun with %d" % (
        got[0]["away"], got[0]["rounds"], got[0]["taken"], got[0]["had"])


@check
def level_fetch_off_way():
    """A way file's way broken off for a weapon is taken up again, back by the places it was left by. The report names both."""
    line = stand_in_ways({
        9: [[1.0, 0.4, 0.0], [2.0, 1.0, 0.0], [3.0, 2.0, 0.0]],
        12: [[2.4, 3.0, 0.0], [1.0, 3.6, 0.0], [-1.0, 4.4, 0.0], [-3.0, 5.0, 0.0], [-6.0, 6.0, 0.0]]},
        start=(0.0, 0.0, 1.0, 0.0))
    _, w, lv, got = fetch_run(ways=line)
    walked = [n for n in lv.kept_notes if n["volume"] == 9]
    assert got[0]["taken"] and w.passed_waits() == [9, 12] and len(walked) == 1 and walked[0]["reached"] >= 3, (
        got, w.passed, lv.kept_notes)
    text = level_report_text(lv.summary(), lv.rows)
    assert "The planned way to a weapon from" in text and "way to an enemy" not in text, text


@check
def level_fetch_same_kind():
    """A weapon of a kind the unit carries gives its rounds as it is walked over, and is not changed for; one of a kind that
    has all the rounds it can gives none, and is let be until more than BRIM_NEAR rounds are gone."""
    class SameKind(ArmsWorld):
        """The one that lies is of a kind the unit holds: its rounds are the unit's once it is walked over."""

        def read(self):
            ArmsWorld.read(self)
            if self.lying and sum(self.lying[1]) and geometry.flat(self.unit(), self.lying[0]) <= 0.7:
                self.held_weapons[0][1][1] += sum(self.lying[1])
                self.lying[1] = [0, 0]
    _, w, _, got = fetch_run(kind=SameKind)
    assert "its rounds are taken" in got[0]["ended"] and sorted(x[0] for x in w.held_weapons) == [10, 11] and \
        w.held_weapons[0][1][1] == 240 and w.passed_waits() == [9, 12], (got, w.held_weapons)

    beside = BesideAWeapon()
    w2, lv = beside.world, beside.answer
    w2.lying[1][:] = [90, 0]
    held = {"index": 10, "loaded": 30, "spare": 90, "slot": 0, "kind": 7}
    lv.arms, lv.brim = {"slot": 0, "held": [held, {"index": 11, "loaded": 9, "spare": 0, "slot": 1, "kind": 8}]}, {}
    pressed = beside.record_push_kinds()
    lv.current_way, lv.vital = None, dict(lv.vital, second=510.0)
    lv.fetch = {"index": next(i for i, _, _ in lv.watcher.objects(common.OBJECT_WEAPON_TYPES) if i not in (10, 11)),
                "walk": {"at": 0}, "place": list(w2.lying[0]), "asked": 500.0, "there": 500.0, "tries": 0,
                "note": {"had": 129}, "way": [], "from": [0.0, 0.0, 1.0], "old": None, "came": 0, "pushes": 0}
    with put_back():
        change(weapon_kinds=lambda watcher, obj: [7])
        while lv.fetch_step(None, None, 0.0, 510.0, place(*w2.lying[0][:2])) and len(pressed) < 20:
            pass
        assert "take" in pressed and lv.brim == {7: 120}, (pressed, lv.brim, lv.fetch)
        asked = []
        for spare in (90, 81, 60):
            held["spare"] = spare
            asked.append(beside.asks(6.0))
    assert asked == [0, 0, 1], asked
    return "180 rounds of its own kind walked over; with 120 of 120 none"


@check
def level_fetch_when():
    """Check when the unit asks for a route to a weapon.
    With a low shield, the unit must be within FETCH_BY of the weapon. With an enemy nearby,
    the unit must be within FETCH_BY and have a shield of at least LEVEL_SHIELD_FULL if it has a shield.
    It skips the detour if the next part of its route
    passes close to the weapon. For a nearby weapon, FETCH_BY_MORE rounds above the lowest
    count among the weapons it carries are enough."""
    beside = BesideAWeapon()
    w, lv = beside.world, beside.answer
    near, off = 9.0 - pickups.FETCH_BY + 0.2, 9.0 - pickups.FETCH_BY - 0.5
    alone = [beside.asks(y, shield) for y, shield in ((near, 0.5), (off, 0.5), (off, 1.0))]
    assert alone == [1, 0, 1], alone
    with put_back():
        threatened = []
        for y, shield, foe in ((near, 1.0, 7.5), (off, 1.0, 7.5), (near, 0.5, 7.5), (near, 1.0, 6.0)):
            level.LevelAnswer.enemies = lambda self: [{"distance": foe}]
            threatened.append(beside.asks(y, shield))
    assert threatened == [1, 0, 0, 1], threatened
    routes = (
        [[2.0, 7.0, 1.0], [2.0, 8.5, 1.0]], [[3.0, 5.0, 1.0], [6.0, 5.0, 1.0]],
        [[4.0, 4.0, 1.0]] * pickups.FETCH_AHEAD + [[2.0, 8.5, 1.0]])
    on_way = [beside.asks(5.3, current_way={"volume": 9, "places": places, "runs": [False] * len(places), "at": 0})
              for places in routes]
    assert on_way == [0, 1, 1], on_way
    more = []
    for rounds, y in ((pickups.FETCH_BY_MORE, 6.0), (pickups.FETCH_BY_MORE - 1, 6.0), (pickups.FETCH_BY_MORE, 4.0)):
        w.lying[1][:] = [rounds, 0]
        more.append(beside.asks(y))
    assert more == [1, 0, 0], (more, lv.arms)


@check
def level_fetch_long_way():
    """A weapon near by with a long way round to it may lie past an edge, and is let be."""
    lv = BesideAWeapon().answer
    lv.planner.whole = True
    for times, went in ((1.0, True), (pickups.FETCH_ROUND - 0.1, True), (pickups.FETCH_ROUND + 1.5, False)):
        lv.fetch, lv.fetched, lv.current_way, lv.vital = None, set(), None, dict(lv.vital, shield=1.0)
        lv.planner.round = times
        steps = [lv.fetch_step(None, None, 0.0, second, place(2.0, 7.4)) for second in (500.0, 500.2)]
        assert steps == [True, went] and (lv.current_way is not None) is went, (times, steps, lv.fetch, lv.current_way)


@check
def level_plan_stale():
    """Check how the unit handles a plan that arrives after it moves away from the requested start.
    An obstacle may now separate the unit from the first point. For a weapon, the unit discards up to
    PLAN_STALES consecutive plans and keeps the next one. For an enemy, discarding a plan restores
    the attempt, and the unit accepts a new plan that arrives while it is still at the start."""
    lv = BesideAWeapon().answer
    here, far, tries = place(2.0, 7.4), place(2.0 + plans.PLAN_MOVE_LIMIT + 0.5, 7.4), []
    lv.planner.whole, lv.vital = True, dict(lv.vital, shield=1.0)
    lv.fetch, lv.fetched, lv.current_way = None, set(), None
    for _ in range(plans.PLAN_STALES + 1):
        before = len(lv.planner.requests)
        lv.fetch_step(None, None, 0.0, 500.0, here)
        lv.fetch_step(None, None, 0.0, 500.2, far)
        tries.append((len(lv.planner.requests) - before, lv.current_way is not None))
    assert tries == [(1, False)] * plans.PLAN_STALES + [(1, True)] and lv.stales == plans.PLAN_STALES, tries
    # (the same for an enemy's plan)
    lv.fetch, lv.current_way = None, None
    assert lv.ask_plan(77, {"to": [2.0, 9.0, 1.0]}, 500.0, here) and lv.take_plan(500.2, far) is None and \
        lv.planned is None and lv.plan_tries[77] == 0 and lv.current_way is None
    assert lv.ask_plan(77, {"to": [2.0, 9.0, 1.0]}, 500.0, here)
    assert lv.take_plan(500.2, here) and lv.current_way is not None


@check
def level_arms_pushes():
    """While a planned way to one weapon is walked no push goes to another that lies nearer. The pushes at one that cannot be
    come to are counted over all the times it is gone for, and are fewer at one behind a wall, that none brings nearer."""
    beside = BesideAWeapon()
    lv = beside.answer
    pushes = beside.record_push_kinds()
    lv.arms = {"held": [{"index": 10, "loaded": 2, "spare": 0, "slot": 0}, {"index": 11, "loaded": 0, "spare": 0, "slot": 1}]}
    lv.with_rounds, lv.retreat, lv.fetch, lv.current_way, lv.arm = {10, 11}, None, {"walk": {"at": 0}}, None, None
    lv.arms_left, lv.arms_pushed = {}, {}
    assert beside.world.lying and not lv.arm_step(None, None, 0.0, 500.0, place(2.0, 6.0)) and not pushes, pushes
    lv.fetch = None
    for k in range(3 * common.LEVEL_ARMS_PUSHES):
        lv.arm_step(None, None, 0.0, 500.0 + k, place(2.0, 6.0))
        lv.arm = None                       # (as another step does that takes the unit in between)
    assert pushes == ["walk"] * common.LEVEL_ARMS_PUSHES, pushes
    pushes[:], lv.arms_left, lv.arms_pushed = [], {}, {}
    for k in range(3 * common.LEVEL_ARMS_PUSHES):
        lv.arm_step(None, None, 0.0, 600.0 + k, place(2.0, 6.0))
    assert pushes == ["walk"] * pickups.ARMS_VAIN, pushes
    return "%d pushes, %d at one behind a wall" % (common.LEVEL_ARMS_PUSHES, pickups.ARMS_VAIN)
