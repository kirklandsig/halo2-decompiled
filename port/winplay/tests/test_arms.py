"""port/winplay/tests/test_arms.py: the weapons in hand and those that lie about: how each is fired, and when another is
fetched."""

import struct

from winplay import geometry, image, memory, player_report
from winplay.player import arms, common, level, pickups, plans, weapons
from winplay.tests.support import change, check, put_back
from winplay.tests.level_worlds import BackScripts
from winplay.tests.fight_worlds import ArmsWatcher, ArmsWorld, FightWatcher, FightWorld, fire_world_run


@check
def level_arms():
    """The weapons the unit holds, read with their rounds: an empty one in hand is changed for the other; an enemy at
    touching distance is struck; with every weapon empty the unit walks up to the enemy and strikes it; with next to no
    rounds and no enemy near it goes to a weapon that lies near its walk and takes it; one it cannot take is let be; the
    report says each."""
    in_hands = lambda **kw: fire_world_run(watcher=ArmsWatcher, kind=ArmsWorld, foe_until=1e9, fight=True, **kw)
    w, lv = in_hands(shield=0.05, body=0.02)
    s = lv.summary()["vitality"]
    assert w.foe_gone is not None and w.deaths == 0 and s["arms"]["swaps"] >= 1 and w.slot == 1 and \
        [p[0] for p in w.passed] == [9, 12], (w.foe_gone, w.deaths, s["arms"], s["fights"], w.passed)
    w2, lv2 = in_hands(rounds=((3, 0), (4, 0)), shield=0.05, body=0.02)
    s2 = lv2.summary()["vitality"]
    assert w2.foe_gone is not None and w2.blown >= 2 and sum(f["charges"] for f in s2["fights"]) >= 1 and \
        [p[0] for p in w2.passed] == [9, 12], (w2.foe_gone, w2.blown, s2["fights"], w2.passed)
    assert any("a blow at an enemy" in r["what"] for r in lv2.rows), "no blow with an empty weapon"
    # an enemy at touching distance, rounds in the weapon: a blow and a burst in one push
    w5, lv5 = in_hands(rounds=((200, 0), (0, 0)), foe=(0.8, 0.5, 1.0), shield=0.05, body=0.02,
                   foe_shield=0.0)
    assert w5.foe_gone is not None and w5.blown >= 1 and w5.held_weapons[0][1][0] < 200 and \
        any("a blow and a burst at an enemy" in r["what"] for r in lv5.rows), (w5.foe_gone, w5.blown, w5.held_weapons)
    # one the blows do not tell on: one of them a fight, then the trigger
    w6, lv6 = in_hands(rounds=((200, 0), (0, 0)), foe=(0.8, 0.5, 1.0), shield=0.05, body=0.02, foe_shield=0.0, tells=False)
    f6 = lv6.summary()["vitality"]["fights"]
    assert w6.foe_gone is not None and f6 and max(f["blows"] for f in f6) <= 1 and sum(f["bursts"] for f in f6) >= 2, (
        w6.foe_gone, w6.blown, f6)
    w3, lv3 = in_hands(rounds=((0, 2), (1, 0)), foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]])
    s3 = lv3.summary()["vitality"]
    t3 = s3["arms"]["weapons gone to"]
    assert t3 and t3[0]["taken"] and w3.lying is None and [p[0] for p in w3.passed] == [9, 12], (t3, w3.passed)
    # one empty weapon beside one with rounds is given up for it too, one with some is not
    w7, lv7 = in_hands(rounds=((0, 2), (90, 0)), foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]])
    w8, lv8 = in_hands(rounds=((20, 2), (90, 0)), foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]])
    assert w7.lying is None and sorted(x[0] for x in w7.held_weapons) == [11, 12] and w8.lying is not None, (
        w7.held_weapons, w8.held_weapons)
    text = "\n".join(player_report.level_text(dict(lv3.summary(), rows=lv3.rows)) + player_report.level_text(
        dict(lv2.summary(), rows=lv2.rows)))
    assert "the weapons held" in text and "a weapon gone to at" in text and "blows" in text and "taken at" in text, text

    class FixedWorld(ArmsWorld):
        """A weapon no hold of the action button takes."""

        def read(self):
            keep = self.lying
            ArmsWorld.read(self)
            if self.lying is None:
                self.lying, self.held_weapons[self.slot] = keep, [10 + self.slot, [0, 0]]
    w4, lv4 = fire_world_run(watcher=ArmsWatcher, kind=FixedWorld, foe_until=1e9, fight=True, rounds=((0, 2), (1, 0)),
                             foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]])
    t4 = lv4.summary()["vitality"]["arms"]["weapons gone to"]
    assert len(t4) == 1 and t4[0]["taken"] is None and t4[0]["holds"] == pickups.ARMS_TRIES and \
        [p[0] for p in w4.passed] == [9, 12], (t4, w4.passed)
    # one in another unit's keeping, in no hand: neither gone to nor pressed over
    w9, lv9 = in_hands(rounds=((0, 2), (1, 0)), foe=(30.0, 30.0, 1.0), lying=[[2.0, 4.5, 1.0], [30, 90]], kept=True)
    assert not lv9.summary()["vitality"]["arms"]["weapons gone to"] and w9.lying and not lv9.lying_arms(w9.unit(), ()) and \
        [p[0] for p in w9.passed] == [9, 12], (lv9.takes, w9.passed)
    # one that a machine or a crate holds is the player's to take, one that a unit or a vehicle holds is not
    reads, wa = {common.OBJECT_PARENT: struct.pack("<i", 0x120063), weapons.ITEM_FLAGS: struct.pack("<I", 4)}, ArmsWatcher(w9)
    wa.read_at = lambda address, size: reads[address]
    got = {}
    for holder in (0, 1, 7, 11, None):
        wa.object_type = lambda handle: holder if handle == 0x120063 else 99
        got[holder] = weapons.lies_free(wa, 0)
    assert got == {0: False, 1: False, 7: True, 11: True, None: False}, got
    # a weapon that heats: let go at HEAT_STOP of its most or when the game has shut it, held again at HEAT_GO
    now, seen = {}, []
    lv9.arms = {"slot": 0, "held": [{"slot": 0, "index": 10, "loaded": 50, "spare": 0, "kind": 0x770010}]}
    lv9.weapon_at, lv9.heat_most, lv9.cools = {10: 0x1000}, {}, set()
    lv9.watcher = wa
    wa.record, wa.read_at = lambda group, handle: 0x8000 if handle == 0x770010 else None, lambda address, size: now.get(address)
    for most, part, shut in ((2.0, 0.0, 0), (2.0, 0.5, 0), (2.0, 0.62, 0), (2.0, 0.4, 0), (2.0, 0.2, 0), (2.0, 0.4, 0),
                             (2.0, 0.3, 2), (2.0, 0.1, 2), (2.0, 0.1, 0)):
        now = {0x8000 + arms.DEFINITION_HEAT: struct.pack("<f", most), 0x1000 + arms.WEAPON_HEAT: struct.pack("<f", most * part),
               0x1000 + arms.WEAPON_STATE: struct.pack("<H", shut)}
        seen.append(lv9.hot())
    assert seen == [False, False, True, True, False, False, True, True, False], seen
    lv9.heat_most = {10: 0.0}
    assert not lv9.hot()                    # (one that does not heat)
    # the type byte, through the headers: 12 bytes an element, its type the fourth
    real, cells = object.__new__(memory.Watcher), {0x500000: 0x600000, 0x600044: 0x700000}
    real.addresses, real.base, real.mem = {memory.UNIT_HEADERS: 0x500000}, image.IMAGE_BASE, 1
    real._read = lambda mem, address, size: struct.pack("<I", cells[address]) if address in cells else \
        bytes([11]) if (address, size) == (0x700000 + 12 * 0x63 + 3, 1) else None
    assert real.object_type(0x120063) == 11 and real.object_type(0x120064) is None and real.object_type(-1) is None
    return "the other weapon after %d rounds, the enemy gone at %.0f s; no rounds: %d blows after %d pushes up to " \
        "it; a weapon %.1f away taken in %d pushes; one that cannot be taken let be, one in a unit's keeping not gone to" % (
            3, w.foe_gone, w2.blown, sum(f["charges"] for f in s2["fights"]), t3[0]["away"], t3[0]["pushes"])


@check
def level_trigger_kind():
    """What a weapon's trigger does while it is held is read from its definition: one that fires on is held whatever its
    magazine, one that fires a shot a pull, or loads up while it is held, is pulled time after time; where the definition is
    not read the magazine says it."""
    class Kinds:
        mem = True
        # (a weapon's handle at its address, its definition, the definition's triggers, the first trigger's behavior)
        triggers = {0x10: 0, 0x20: 1, 0x30: 2, 0x40: None}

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
    got = [weapons.weapon_trigger(Kinds(), k) for k in (0x10, 0x20, 0x30, 0x40)]
    assert got == [0, 1, 2, None], got
    w = FightWorld([0.0, 0.0, 1.6], {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, (9,))
    lv = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
    lv.with_rounds, lv.most_loaded, lv.triggers = {1, 2}, {1: 30, 2: 80}, dict(zip((0x10, 0x20, 0x30, 0x40), got))
    pulls = [[lv.pulls({"index": i, "kind": k}) for k in (0x10, 0x20, 0x30, 0x40)] for i in (1, 2)]
    assert pulls == [[False, True, True, True], [False, True, True, False]] and not lv.pulls(None), pulls
    return "held for one kind of three, pulled for two, and by the magazine where it is not told"


@check
def level_charge():
    """A weapon with a charge has no rounds and no magazine: what is left of its charge counts as rounds, so it is taken up
    when it lies near and the unit has next to nothing, fires, and is empty once the charge is gone. One with a magazine and
    no round, or with nothing left, is not gone to, nor is one of a kind held already or one that no player may take."""
    class ChargeWatcher(ArmsWatcher):
        """ArmsWatcher whose lying weapon (12) has a charge: its loaded rounds stand for it. MAGAZINES: how many its
        definition has."""
        magazines, same, like, flags = 0, None, -1, 0

        def record(self, step, handle):
            assert step == "!" and handle in (0x000c0012, 0x000d0010, 0x000e0014), (step, handle)
            return 0x7000000 if handle == 0x000c0012 else 0x7001000

        def read_at(self, address, size):
            w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
            if address == 0x7000000 + weapons.DEFINITION_MAGAZINES:
                return struct.pack("<i", self.magazines)
            if address == 0x7001000 + weapons.DEFINITION_MAGAZINES:
                return struct.pack("<i", 1)
            if address in (0x7000000 + weapons.DEFINITION_TRIGGERS, 0x7001000 + weapons.DEFINITION_TRIGGERS):
                return struct.pack("<iI", 0, 0)
            if address in (0x7000000 + weapons.DEFINITION_FLAGS, 0x7001000 + weapons.DEFINITION_FLAGS):
                return struct.pack("<I", self.flags if address < 0x7001000 else 1)
            if address in (0x7000000 + weapons.DEFINITION_LIKE, 0x7001000 + weapons.DEFINITION_LIKE):
                return struct.pack("<i", self.like if address < 0x7001000 else -1)
            held = next((x[1] for x in w.held_weapons if x[0] == 12), w.lying[1] if w.lying else None)
            if idx == 12 and held is not None and at in (arms.WEAPON_ROUNDS, weapons.WEAPON_USED, 0):
                return struct.pack("<2h", 0, 0) if at == arms.WEAPON_ROUNDS else struct.pack("<i", 0x000c0012) if at == 0 \
                    else struct.pack("<f", 1.0 - sum(held) / float(weapons.CHARGE_ROUNDS))
            if at in (weapons.WEAPON_USED, 0) and 10 <= idx <= 11:
                return struct.pack("<i", 0x000c0012 if idx == self.same else 0x000e0014 if idx == 10 else 0x000d0010) \
                    if at == 0 else struct.pack("<f", 0.0)
            return ArmsWatcher.read_at(self, address, size)

    def go(left=60, magazines=0, same=None, like=-1, flags=2, **world):
        ChargeWatcher.magazines, ChargeWatcher.same, ChargeWatcher.like, ChargeWatcher.flags = magazines, same, like, flags
        w, lv = fire_world_run(watcher=ChargeWatcher, kind=ArmsWorld, foe_until=1e9, fight=True,
                               lying=[[2.0, 4.5, 1.0], [left, 0]], **dict({"rounds": ((2, 0), (1, 0))}, **world))
        return w, lv, lv.summary()["vitality"]["arms"]["weapons gone to"]
    w, lv, t = go(foe=(30.0, 30.0, 1.0), magazines=1)
    assert not t and w.lying is not None, t         # (an empty weapon with a magazine, and the held ones empty too)
    w2, lv2, t2 = go(foe=(30.0, 30.0, 1.0), left=0)
    assert not t2 and w2.lying is not None, t2
    w3, lv3, t3 = go(foe=(30.0, 30.0, 1.0))
    assert t3 and t3[0]["taken"] and t3[0]["rounds"] == 60 and w3.lying is None and \
        [p[0] for p in w3.passed] == [9, 12] and any(x["index"] == 12 and x["loaded"] == 60 for x in lv3.arms["held"]), (
            t3, w3.passed, lv3.arms)
    # one of a kind the unit has beside the weapon it would give up: the game gives no second one, so it is left; one of
    # the kind it would give up is changed for it
    w4, lv4, t4 = go(foe=(30.0, 30.0, 1.0), same=10)
    w5, lv5, t5 = go(foe=(30.0, 30.0, 1.0), same=11)
    assert not t4 and w4.lying is not None and [p[0] for p in w4.passed] == [9, 12] and t5 and t5[0]["taken"], (t4, t5, w4.passed)
    # the same for one whose definition names the held one's as its kind
    w6, _, t6 = go(foe=(30.0, 30.0, 1.0), like=0x000e0014)
    _, _, t7 = go(foe=(30.0, 30.0, 1.0), like=0x000d0010)
    assert not t6 and w6.lying is not None and t7 and t7[0]["taken"], (t6, t7)
    # one that no player may take is left, and counted
    w8, lv8, t8 = go(foe=(30.0, 30.0, 1.0), flags=weapons.BARRED | 2)
    left = [x.summary()["vitality"]["arms"]["weapons no player may take"] for x in (lv8, lv3)]
    assert not t8 and w8.lying is not None and left == [[60], []] and [p[0] for p in w8.passed] == [9, 12], (t8, left, w8.passed)
    weapon = {"index": 12, "loaded": 0, "spare": 0, "slot": 0}
    assert lv3.empty(weapon) and not lv3.empty(dict(weapon, loaded=1))
    # one that fires nothing (a blade): its charge the same after a while of the trigger. Without rounds from then on, and
    # none of its kind is gone to
    told, lv3.hot = [], lambda: False
    for each, count in ((6, 40), (0, 0), (0, 40)):      # it falls; the trigger is not held; the blade
        lv3.mute, lv3.tried, lv3.fight = set(), None, {"note": {"aim": [0, 0, 0]}}
        for k in range(8):
            lv3.fight["note"]["aim"][2] += count // 4
            told.append(lv3.fires_not(12, 60 - k * each, 700.0 + k))
        lv3.fight = None
    assert told == [False] * 20 + [True] * 4, told
    kind = weapons.weapon_kind(lv3.watcher, 0x10000 * 13)
    lv3.mute = {kind}
    assert kind == 0x000c0012 and lv3.barred(12, 0x10000 * 13, 60)
    return "one with 3 quarters of its charge counted as %d rounds and taken at %.0f s; one with a magazine and no round, " \
        "one used up, one of a kind held already (its own, or one its definition names) and one no player may take, left" % (
            t3[0]["rounds"], t3[0]["taken"])


@check
def level_fetch():
    """A weapon with many more rounds that lies further off is fetched by a planned way while the unit still has some, and
    the way broken off for it is taken up again, back by the places it was left by; one of a kind the unit carries gives its
    rounds as it is walked over, and is not changed for; with rounds enough, or a weapon with few, or no way to it, none is.
    """
    class Stub:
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
            return {"id": number, "whole": True, "length": self.round * geometry.flat(u, to), "left": 0.0, "seconds": 0.1, "way": [
                [u[0] + (to[0] - u[0]) * k / 4.0, u[1] + (to[1] - u[1]) * k / 4.0, u[2], "walk"] for k in (1, 2, 3)] + [
                    [to[0], to[1] - 0.3, to[2], "walk"]]}

    class SameKind(ArmsWorld):
        """The one that lies is of a kind the unit holds: its rounds are the unit's once it is walked over."""

        def read(self):
            ArmsWorld.read(self)
            if self.lying and sum(self.lying[1]) and geometry.flat(self.unit(), self.lying[0]) <= 0.7:
                self.held_weapons[0][1][1] += sum(self.lying[1])
                self.lying[1] = [0, 0]

    def go(whole=True, rounds=((40, 60), (0, 0)), lying=(60, 120), kind=ArmsWorld, **kw):
        stub, begin = Stub(whole), level.LevelAnswer.__init__

        def noted(self, *args, **more):
            begin(self, *args, **more)
            self.planner = stub
        with put_back():
            level.LevelAnswer.__init__ = noted
            w, lv = fire_world_run(watcher=ArmsWatcher, kind=kind, foe_until=1e9, fight=True, foe=(40.0, 40.0, 1.0), rounds=rounds,
                                   lying=[[2.0, 9.0, 1.0], list(lying)], **kw)
        return [q for q in stub.requests if "to" in q], w, lv, lv.summary()["vitality"]["arms"]["weapons fetched"]
    asked, w, lv, got = go()
    assert len(asked) == 1 and asked[0]["to"][:2] == [2.0, 9.0] and got[0]["taken"] and w.lying is None and \
        sorted(x[0] for x in w.held_weapons) == [10, 12] and [p[0] for p in w.passed] == [9, 12], (
            asked, got, w.held_weapons, w.passed)
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "a weapon with 180 rounds" in text and "; the button held 0." in text and "the weapon is taken, at" in text, text
    # from a way file's way: broken off, and taken up again from the place it was left at
    line = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        9: [[1.0, 0.4, 0.0], [2.0, 1.0, 0.0], [3.0, 2.0, 0.0]],
        12: [[2.4, 3.0, 0.0], [1.0, 3.6, 0.0], [-1.0, 4.4, 0.0], [-3.0, 5.0, 0.0], [-6.0, 6.0, 0.0]]}}
    asked2, w2, lv2, got2 = go(ways=line)
    k2 = [n for n in lv2.kept_notes if n["volume"] == 9]
    assert got2[0]["taken"] and [p[0] for p in w2.passed] == [9, 12] and len(k2) == 1 and k2[0]["reached"] >= 3, (
        got2, w2.passed, lv2.kept_notes)
    asked3, w3, lv3, got3 = go(kind=SameKind)
    assert "its rounds are taken" in got3[0]["ended"] and sorted(x[0] for x in w3.held_weapons) == [10, 11] and \
        w3.held_weapons[0][1][1] == 240 and [p[0] for p in w3.passed] == [9, 12], (got3, w3.held_weapons)
    # none: rounds enough, few in the other, no way to it (asked for once)
    assert not go(rounds=((40, 60), (60, 30)))[0] and not go(lying=(20, 20))[0]
    asked4, w4, lv4, got4 = go(whole=False)
    assert len(asked4) == 1 and not got4 and w4.lying and [p[0] for p in w4.passed] == [9, 12], (asked4, got4, w4.passed)
    # One within FETCH_BY is asked for with the shield low too, one further off only with the shield full
    for shield, y, more in ((0.5, 9.0 - pickups.FETCH_BY + 0.2, 1), (0.5, 9.0 - pickups.FETCH_BY - 0.5, 0), (1.0, 9.0 - pickups.FETCH_BY - 0.5, 1)):
        lv4.fetch, lv4.fetched, lv4.vital = None, set(), dict(lv4.vital, shield=shield)
        before = len(lv4.planner.requests)
        lv4.fetch_step(None, None, 0.0, 500.0, {"unit centre": [2.0, y, 1.0], "direction": [1.0, 0.0, 0.0]})
        assert len(lv4.planner.requests) - before == more, (shield, y, more, lv4.planner.requests[before:])
    # one near by, but with a long way round to it, lies past an edge: let be
    for round_, went in ((1.0, True), (pickups.FETCH_ROUND - 0.1, True), (pickups.FETCH_ROUND + 1.5, False)):
        lv4.fetch, lv4.fetched, lv4.vital, lv4.kept = None, set(), dict(lv4.vital, shield=1.0), None
        lv4.planner.whole, lv4.planner.round = True, round_
        here = {"unit centre": [2.0, 7.4, 1.0], "direction": [1.0, 0.0, 0.0]}
        assert lv4.fetch_step(None, None, 0.0, 500.0, here) and lv4.fetch_step(None, None, 0.0, 500.2, here) is went and \
            (lv4.kept is not None) is went, (round_, went, lv4.fetch, lv4.kept)
    # a plan that comes when the unit has left the place it was asked from is not walked (its first place lies across what
    # is between them): asked for anew, PLAN_STALES times at most
    far, tries = {"unit centre": [2.0 + plans.PLAN_LEFT + 0.5, 7.4, 1.0], "direction": [1.0, 0.0, 0.0]}, []
    lv4.fetch, lv4.fetched, lv4.kept, lv4.planner.round = None, set(), None, 1.0
    for k in range(plans.PLAN_STALES + 1):
        asked6 = len(lv4.planner.requests)
        lv4.fetch_step(None, None, 0.0, 500.0, here)
        lv4.fetch_step(None, None, 0.0, 500.2, far)
        tries.append((len(lv4.planner.requests) - asked6, lv4.kept is not None))
    assert tries == [(1, False)] * plans.PLAN_STALES + [(1, True)] and lv4.stales == plans.PLAN_STALES, tries
    lv4.fetch, lv4.kept = None, None
    assert lv4.ask_plan(77, {"to": [2.0, 9.0, 1.0]}, 500.0, here) and lv4.take_plan(500.2, far) is None and \
        lv4.planned is None and lv4.plan_tries[77] == 0 and lv4.kept is None
    assert lv4.ask_plan(77, {"to": [2.0, 9.0, 1.0]}, 500.0, here) and lv4.take_plan(500.2, here) and lv4.kept is not None
    lv4.fetch, lv4.kept, lv4.planner.whole = None, None, False
    # an enemy near, and no fight with it: only a weapon close by, and only with the shield full
    whole, foes = lv4.vital, lv4.enemies
    for shield, y, foe, more in ((1.0, 9.0 - pickups.FETCH_BY + 0.2, 7.5, 1), (1.0, 9.0 - pickups.FETCH_BY - 0.5, 7.5, 0),
                                 (0.5, 9.0 - pickups.FETCH_BY + 0.2, 7.5, 0), (1.0, 9.0 - pickups.FETCH_BY + 0.2, 6.0, 1)):
        lv4.fetch, lv4.fetched, lv4.vital = None, set(), dict(whole, shield=shield)
        lv4.enemies = lambda: [{"distance": foe}]
        before = len(lv4.planner.requests)
        lv4.fetch_step(None, None, 0.0, 500.0, {"unit centre": [2.0, y, 1.0], "direction": [1.0, 0.0, 0.0]})
        assert len(lv4.planner.requests) - before == more, (shield, y, foe, more, lv4.planner.requests[before:])
    lv4.enemies = foes
    # and none that the way passes close by further on
    for places, more in (([[2.0, 7.0, 1.0], [2.0, 8.5, 1.0]], 0), ([[3.0, 5.0, 1.0], [6.0, 5.0, 1.0]], 1),
                         ([[4.0, 4.0, 1.0]] * pickups.FETCH_AHEAD + [[2.0, 8.5, 1.0]], 1)):
        lv4.fetch, lv4.fetched, lv4.vital, before = None, set(), dict(whole), len(lv4.planner.requests)
        lv4.kept = {"volume": 9, "places": places, "runs": [False] * len(places), "at": 0}
        lv4.fetch_step(None, None, 0.0, 500.0, {"unit centre": [2.0, 5.3, 1.0], "direction": [1.0, 0.0, 0.0]})
        assert len(lv4.planner.requests) - before == more, (places, more, lv4.planner.requests[before:])
    lv4.kept = None
    # and one so near needs only FETCH_BY_MORE more than the held one with least
    for rounds, y, more in ((pickups.FETCH_BY_MORE, 6.0, 1), (pickups.FETCH_BY_MORE - 1, 6.0, 0), (pickups.FETCH_BY_MORE, 4.0, 0)):
        lv4.fetch, lv4.fetched, w4.lying[1][:] = None, set(), [rounds, 0]
        before = len(lv4.planner.requests)
        lv4.fetch_step(None, None, 0.0, 500.0, {"unit centre": [2.0, y, 1.0], "direction": [1.0, 0.0, 0.0]})
        assert len(lv4.planner.requests) - before == more, (rounds, y, more, lv4.arms, lv4.planner.requests[before:])
    # one of a kind held that has all the rounds it can gives none: let be until some are fired
    in_hands, w4.lying[1][:], pressed = lv4.arms, [90, 0], []
    with put_back():
        change(weapon_kinds=lambda watcher, obj: [7])
        held = {"index": 10, "loaded": 30, "spare": 90, "slot": 0, "kind": 7}
        lv4.arms, lv4.brim = {"slot": 0, "held": [held, {"index": 11, "loaded": 9, "spare": 0, "slot": 1, "kind": 8}]}, {}
        here, push, lv4.kept = {"unit centre": list(w4.lying[0]), "direction": [1.0, 0.0, 0.0]}, lv4._push, None
        index = next(i for i, _, _ in lv4.watcher.objects(common.OBJECT_WEAPON_TYPES) if i not in (10, 11))
        lv4._push, lv4.vital = lambda *a, **k: pressed.append(a[5]), dict(whole, second=510.0)
        lv4.fetch = {"index": index, "walk": {"at": 0}, "place": list(w4.lying[0]), "asked": 500.0, "there": 500.0,
                     "tries": 0, "note": {"had": 129}, "way": [], "from": [0.0, 0.0, 1.0], "old": None, "came": 0,
                     "pushes": 0}
        while lv4.fetch_step(None, None, 0.0, 510.0, here) and len(pressed) < 20:
            pass
        assert "take" in pressed and lv4.brim == {7: 120}, (pressed, lv4.brim, lv4.fetch)
        for spare, more in ((90, 0), (81, 0), (60, 1)):
            held["spare"], lv4.fetch, lv4.fetched, before = spare, None, set(), len(lv4.planner.requests)
            lv4.fetch_step(None, None, 0.0, 520.0, {"unit centre": [2.0, 6.0, 1.0], "direction": [1.0, 0.0, 0.0]})
            assert len(lv4.planner.requests) - before == more, (spare, more, lv4.planner.requests[before:])
    lv4.arms, lv4._push, lv4.brim, lv4.fetch = in_hands, push, {}, None
    # While a planned way to one weapon is walked no push goes to another that lies nearer, and the pushes at
    # one that cannot be come to are counted over all the times it is gone for
    pushes, (w5, lv5) = [], (w4, lv4)
    lv5._push = lambda *a, **k: pushes.append(a[5])
    lv5.arms = {"held": [{"index": 10, "loaded": 2, "spare": 0, "slot": 0}, {"index": 11, "loaded": 0, "spare": 0, "slot": 1}]}
    lv5.with_rounds, lv5.retreat, lv5.fetch, lv5.kept, lv5.arm, lv5.arms_left = {10, 11}, None, {"walk": {"at": 0}}, None, None, {}
    lv5.arms_pushed = {}
    r5 = {"unit centre": [2.0, 6.0, 1.0], "direction": [1.0, 0.0, 0.0]}
    assert w5.lying and not lv5.arm_step(None, None, 0.0, 500.0, r5) and not pushes, pushes
    lv5.fetch = None
    for k in range(3 * common.LEVEL_ARMS_PUSHES):
        lv5.arm_step(None, None, 0.0, 500.0 + k, r5)
        lv5.arm = None                      # (as another step does that takes the unit in between)
    assert pushes == ["walk"] * common.LEVEL_ARMS_PUSHES, pushes
    # (at one behind a wall, that no push brings nearer, fewer)
    pushes[:], lv5.arms_left, lv5.arms_pushed = [], {}, {}
    for k in range(3 * common.LEVEL_ARMS_PUSHES):
        lv5.arm_step(None, None, 0.0, 600.0 + k, r5)
    assert pushes == ["walk"] * pickups.ARMS_VAIN, pushes
    return "one %.1f away with %d rounds taken at %.0f s of a walk begun with %d; the way broken off walked to its end; one of its " \
        "own kind: its rounds alone; one close by with the shield low too" % (got[0]["away"], got[0]["rounds"], got[0]["taken"], got[0]["had"])
