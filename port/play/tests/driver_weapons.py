"""Check how the driver counts ammunition, uses a blade, reloads and finds another weapon.
Start with weapons_are_read for carried weapons and LyingAbout for weapons on the ground.
See blade_by_need for weapon changes, loaded_in_a_lull for reloads and racks_when for trips to racks.
The checks for object positions and the log of nearby objects start at position_limits."""
import math
import struct
from unittest.mock import patch

from driver import objects, watches, weapons
from driver.enemies import Actor
from driver.levels import level3
from driver.watches import Vitality
from tests.common import AHEAD, ORIGIN, check, fighter, framed, in_world, load_drive, pool_handle
from tests.worlds import read_memory_range

# The low byte selects the right hand's slot, the high byte the left hand's. An empty hand reads 0xff.
RIGHT_SLOT_0, RIGHT_SLOT_1, BOTH_SLOTS_0_3 = 0xff00, 0xff01, 0x0300
HANDLES = 0xe1000003, 0xe1000004, 0xffffffff, 0xe1000005            # the unit's four weapons, the third no weapon
CHARGE = watches.weapon_specs(1).spent                              # how much of the second one's charge is spent
CALM = {"vitality": Vitality(30.0, 70.0, 1.0, 1.0), "actors": [], "weapon": 5}               # nobody near, and unhurt


def carried(held, **more):
    """Return what is read of the unit's four weapon slots. held is the value of watches.HELD: what is in its hands.
    Slot 0 has 0x24 rounds loaded and 0x6c spare, slot 1 has none and slot 3 has 7. Slot 2 is empty: the rounds
    read there must not count. more adds readings or replaces some."""
    reads = {watches.HELD: held}
    for i, (handle, both) in enumerate(zip(HANDLES, (0x0024006c, 0, 0x00090009, 7))):
        reads.update(zip(watches.weapon_specs(i), (handle, both)))
    return dict(reads, **more)


def as_read(v):
    """A float as link.py gives it, its four bytes."""
    return v if v is None else struct.pack("<f", v)


@check
def weapons_are_read():
    """The rounds of the weapon in hand, or of the two in both hands, and the most that another one has."""
    first = 0x24 + 0x6c
    assert watches.rounds(carried(RIGHT_SLOT_1)) == (0, first) and watches.rounds(carried(RIGHT_SLOT_0)) == (first, 7)
    assert watches.rounds(carried(BOTH_SLOTS_0_3)) == (first + 7, 0) and watches.rounds({}) == (None, None)
    for held, right, left in ((RIGHT_SLOT_0, HANDLES[0], None), (BOTH_SLOTS_0_3, HANDLES[0], HANDLES[3]),
                              (0xffff, None, None)):
        reads = carried(held)
        assert (watches.weapon_held(reads), watches.weapon_held(reads, watches.LEFT)) == (right, left), hex(held)
    assert watches.weapon_held({}) is None
    drive = load_drive()
    weapon = "g_object_headers->0x44->8+[wp1&0xffff]*12->"
    assert watches.weapon_specs(1)[1:] == (weapon + "0x22a", weapon + "0x184:float")
    definition = "g_tag_instances->8+[wd1&0xffff]*16->"
    assert watches.magazine_specs(1)[1:] == [definition + "0x2c0", definition + "0x2c4->0xa:2"]
    assert watches.RIDE_ROOM[1:] == ["g_tag_instances->8+[ridekind&0xffff]*16->0x1c8",
                                     "g_tag_instances->8+[ridekind&0xffff]*16->0x1cc"]
    for spec in [*carried(0), CHARGE] + [w for i in range(4) for w in watches.magazine_specs(i)]:
        assert spec in drive.WATCHES, spec


@check
def charges_are_read():
    """Check how the driver counts an energy weapon's remaining charge in hundredths.
    With no rounds, it counts the charge once some is spent and treats 98 percent spent or more as empty.
    A full charge counts only if the weapon definition shows no magazine or a magazine that holds no rounds.
    With a magazine that holds rounds and zero charge spent, an empty gun stays empty."""
    first = 0x24 + 0x6c
    for spent, left in ((0.0, 0), (0.25, 75), (0.97, 3), (0.99, 0), (1.0, 0), (None, 0)):
        for value in (spent, as_read(spent)):
            assert watches.rounds(carried(RIGHT_SLOT_1, **{CHARGE: value})) == (left, first), value
    for spent, magazine, left in ((0.0, (0, None), 100), (0.0, (1, 36), 0), (0.0, (1, 0), 100), (0.25, (0, None), 75),
                                  (1.0, (0, None), 0), (None, (0, None), 0)):
        reads = carried(RIGHT_SLOT_1, **dict(zip(watches.magazine_specs(1)[1:], magazine)))
        reads[CHARGE] = as_read(spent)
        assert watches.rounds(reads) == (left, first), (spent, magazine, watches.rounds(reads))
    reads = carried(RIGHT_SLOT_0, **dict(zip(watches.magazine_specs(1)[1:], (0, None))))
    assert watches.rounds(dict(reads, **{CHARGE: 0.25})) == (first, 75)


class LyingAbout:
    """The game's pool with these weapons in it, each (place, spare and loaded rounds, share of its charge spent, kind),
    and with one that is carried and an object that is no weapon. Kind 0 has a magazine, 1 fires from a charge, 2 is a
    blade, and 3 and 4 fire once a pull, with recovery times of 0.3 and 0.1 seconds. 0 and 3 can be held in both
    hands. Only 1 can overheat."""
    TABLE, KINDS, POOL = 0x100000, 0x200000, 0x300000

    def __init__(self, *weapons):
        header = objects.POOL_HEADER
        kinds = ((1, 36, 1, 0, 0.1), (1, 0, 1, 3, 0.1), (0, 0, 0, 0, 0.0), (1, 12, 1, 1, 0.3), (1, 12, 1, 1, 0.1))
        self.parts = {self.POOL: bytearray(header.size * watches.POOL_SIZE),
                      self.TABLE: bytearray(objects.DEFINITION_ENTRY_SIZE * len(kinds))}
        for kind, (magazines, most, triggers, behavior, recovery) in enumerate(kinds):
            at = self.KINDS + 0x1000 * kind
            pointer = objects.DEFINITION_ENTRY_SIZE * kind + objects.DEFINITION_POINTER_OFFSET
            struct.pack_into("<I", self.parts[self.TABLE], pointer, at)
            self.parts[at] = bytearray(objects.PARTS + 24)
            struct.pack_into("<I", self.parts[at], objects.FLAGS, objects.PAIRS if kind in (0, 3) else 0)
            struct.pack_into("<f", self.parts[at], objects.OVERHEATS_AT, 2.0 if kind == 1 else 0.0)
            struct.pack_into("<iIiIiI", self.parts[at], objects.PARTS, magazines, at + 0x800, triggers, at + 0x900,
                             2 * triggers, at + 0xa00)
            self.parts[at + 0x800] = struct.pack("<10x2h", most, 0)
            self.parts[at + 0x900] = struct.pack("<6x2h", behavior, 1)          # (the second of its barrels)
            self.parts[at + 0xa00] = bytearray(2 * objects.BARREL_SIZE)
            struct.pack_into("<f", self.parts[at + 0xa00], objects.BARREL_SIZE + objects.RECOVERY, recovery)
            struct.pack_into("<f", self.parts[at + 0xa00], objects.HEAT_A_SHOT, 0.25)
        rows = [(w, objects.WEAPON, 0xffffffff) for w in weapons]
        extra = ((1.0, 0.0, 0.0), 90, 30, 0.0, 0)
        rows += [(extra, objects.VEHICLE, 0xffffffff), (extra, objects.WEAPON, 0xe1000005)]
        for i, ((place, spare, loaded, spent, kind), sort, held) in enumerate(rows):
            raw, at = bytearray(objects.ROUNDS + 4), 0x400000 + 0x1000 * i
            header.pack_into(self.parts[self.POOL], header.size * (i + 7), 0xe100 + i, 1, sort, 0, at)
            struct.pack_into("<I", raw, 0, 0xab0000 + kind)
            struct.pack_into("<I", raw, objects.PARENT, held)
            struct.pack_into("<3f", raw, objects.PLACE, *place)
            struct.pack_into("<f", raw, objects.CHARGE_SPENT, spent)
            struct.pack_into("<2h", raw, objects.ROUNDS, spare, loaded)
            self.parts[at] = raw
        self.reads = {watches.POOL: self.POOL, watches.DEFINITIONS: self.TABLE}

    def memory(self, address, size):
        return read_memory_range(self.parts.items(), address, size)


@check
def weapons_that_lie_about():
    """Check which weapons the driver lists on the ground and how much ammunition each has.
    It counts rounds or hundredths of a charge. It omits blades and weapons that somebody carries."""
    there = LyingAbout(((3.0, 0.0, 0.0), 90, 30, 0.0, 0), ((4.0, 0.0, 0.0), 0, 0, 0.0, 0),
                       ((5.0, 0.0, 0.0), 7, 7, 0.25, 1), ((2.0, 0.0, 0.0), 0, 0, 0.0, 2))
    d, _, _ = fighter([])
    d.memory = there.memory
    assert [(place, left, make.pairs) for place, left, make in d.weapons_lying(there.reads)] == [
        ((3.0, 0.0, 0.0), 120, True), ((4.0, 0.0, 0.0), 0, True), ((5.0, 0.0, 0.0), 75, False)]
    assert not d.weapons_lying({}) and not d.weapons_lying({watches.POOL: there.POOL})


@check
def what_a_weapon_is():
    """Check what make_of reads from a weapon's definition: whether it fires at all, whether from a charge, the ticks
    between two pulls if it fires once a pull, whether another can be held beside it, the heat at which it stops firing,
    and the fraction of that heat that a shot adds. A definition once read is kept. Where there is none, make_of
    gives None and reads nothing more."""
    there = LyingAbout()
    d, _, _ = fighter([])
    d.memory = there.memory
    assert [tuple(d.make_of(0xab0000 + kind, there.TABLE)) for kind in range(5)] == [
        (True, False, None, True, 0.0, 0.0), (True, True, None, False, 2.0, 0.125), (False, True, None, False, 0.0, 0.0),
        (True, False, 11, True, 0.0, 0.0), (True, False, objects.PULL_LEAST, False, 0.0, 0.0)]
    d.s["makes"][0xab0004] = ("noted before the driver's files were loaded again",)
    assert d.make_of(0xab0004, there.TABLE).pull == objects.PULL_LEAST
    there.parts.clear()
    assert d.make_of(0xab0003, there.TABLE).pull == 11
    asked = []
    d.memory = lambda at, size: asked.append(at) or bytes(size)
    assert d.make_of(0xab0005, there.TABLE) is None and len(asked) == 1, "nothing is read where no definition is"


@check
def hot_weapon_left_to_cool():
    """The trigger is let go before the weapon overheats, and pulled again once it has cooled, or has got over it. A
    weapon that cannot overheat is never waited for."""
    foe = Actor(3, 60, 3, (5.0, 0.0, 0.0), 2, 0.5)
    for kind, looks in ((1, ((1.3, 0, False), (1.5, 0, True), (1.0, 0, True), (0.5, 0, False), (0.4, 2, True), (0.2, 0, False))),
                        (0, ((9.0, 0, False),))):
        there = LyingAbout(((3.0, 0.0, 0.0), 0, 0, 0.25, kind))
        weapon, record = pool_handle(0xe100, 7), there.parts[0x400000]
        d, _, _ = fighter([foe])
        d.memory, reads = there.memory, dict(there.reads, **carried(RIGHT_SLOT_0))
        reads[watches.weapon_specs(0).handle] = weapon
        for heat, flags, cools in looks:
            struct.pack_into("<H", record, objects.WEAPON_FLAGS, flags)
            struct.pack_into("<f", record, objects.HEAT, heat)
            d.mind_the_heat(reads, {weapon: d.make_of(0xab0000 + kind, there.TABLE)})
            f = {"at_it": 0, "blows": 0, "bursts": 0}
            fires = any("down right-trigger" in line for _, line in d.hands(f, 1000, ORIGIN, 5.0, foe, True, True, 0))
            assert d.s["cooling"] == cools and fires != cools, (kind, heat, flags, d.s["cooling"], fires)


@check
def weapon_that_two_shots_overheat():
    """The trigger is let go sooner with a weapon that heats much a shot: once the next shot would overheat it. One that a
    single shot overheats is fired from cold."""
    for shot, looks in ((0.65, ((0.3, False), (0.36, True), (0.31, True), (0.29, False))),
                        (1.0, ((0.0, False), (0.06, True), (0.04, False)))):
        there = LyingAbout(((3.0, 0.0, 0.0), 0, 0, 0.25, 1))
        weapon, record = pool_handle(0xe100, 7), there.parts[0x400000]
        d, _, _ = fighter([])
        d.memory, reads = there.memory, dict(there.reads, **carried(RIGHT_SLOT_0))
        reads[watches.weapon_specs(0).handle] = weapon
        for heat, cools in looks:
            struct.pack_into("<f", record, objects.HEAT, 2.0 * heat)
            d.mind_the_heat(reads, {weapon: d.make_of(0xab0001, there.TABLE)._replace(shot_heat=shot)})
            assert d.s["cooling"] == cools, (shot, heat)


@check
def blade_by_need():
    """Check when the driver switches between a blade and a gun.
    It switches to a gun with more than two rounds.
    It switches back when the gun reads empty and the other weapon shows no rounds, except on later levels.
    A new gun gets ten full bursts without damage. It skips either switch during a pickup trip or while seated.
    It also waits 60 ticks after strike checks for enemies and 150 ticks after the switch recorded in swapped.
    A blade counts as empty whether held or carried."""
    there = LyingAbout()
    for held, spare, cutting, away, more in (
            (0, 40, 0, True, {}), (0, 0, 0, False, {}), (0, 40, 990, False, {}), (1, 40, 0, False, {}), (1, 1, 0, False, {}),
            (1, 0, 0, True, {}), (1, 0, 0, False, {"later": 112}), (1, 0, 0, False, {"swapped": 900}),
            (1, 0, 0, False, {"fresh": HANDLES[1]}), (1, 40, 0, False, {"fresh": HANDLES[1]})):
        d, sent, _ = fighter([])
        d.s.update(more)
        d.memory = there.memory
        reads = dict(there.reads, **{watches.HELD: RIGHT_SLOT_1 if held else RIGHT_SLOT_0})
        for i, (handle, both, kind) in enumerate(((HANDLES[0], 0, 0xab0002), (HANDLES[1], spare, 0xab0003))):
            reads.update(zip(watches.weapon_specs(i), (handle, both, as_read(0.0))))
            reads.update(zip(watches.magazine_specs(i), (kind, 1 if i else 0, 12)))
        d.s["cutting"] = cutting
        d.weapon_in_hand(1000, reads)
        assert d.s["blades"] == [HANDLES[0]] and d.single() == bool(held), d.s
        assert d.s["rounds"] == ((spare, 0) if held else (0, spare)), d.s["rounds"]
        assert sent == (["+0 " + weapons.OTHER_WEAPON] if away else []), (held, spare, cutting, sent)
        assert ("fresh" in d.s) == ("fresh" in more and not spare), (spare, more)


@check
def loaded_in_a_lull():
    """Check when the driver reloads a weapon with a 36-round magazine.
    It needs fewer than 18 rounds loaded, spare rounds and no enemy nearby. It reloads at most once
    every 150 ticks. It waits during a fight even with a distant enemy, after a hit, during a run,
    on a trip to another weapon, while boarding, seated, getting out or holding the same button at a control.
    It skips these reloads on later levels."""
    there, near = LyingAbout(), Actor(3, 60, 3, (6.0, 0.0, 0.0), 0, 2.0)
    for left, loaded, more, presses in (
            (90, 17, {}, 1), (90, 0, {}, 1), (90, 18, {}, 0), (0, 5, {}, 0), (90, 5, {"actors": [near]}, 0),
            (90, 5, {"hit_at": 950}, 0), (90, 5, {"rush": 990}, 0), (90, 5, {"take": {"t0": 990}}, 0),
            (90, 5, {"board": {}}, 0), (90, 5, {"fight": {"on": True}}, 0), (90, 5, {"fight": {"ended": 0}}, 1),
            (90, 5, {"later": 112}, 0), (90, 5, {"loads_at": 900}, 0), (90, 5, {"loads_at": 5000}, 1),
            (90, 5, {"pressed6": 970}, 0), (90, 5, {"pressed7": 970}, 0), (90, 5, {"grab7": 970}, 0),
            (90, 5, {"grab7": 950}, 1)):
        d, sent, _ = fighter([])
        d.s.update(more)
        d.memory, reads = there.memory, dict(there.reads, **{watches.HELD: RIGHT_SLOT_1})
        reads.update(zip(watches.weapon_specs(1), (0xe1000003, left | loaded << 16, as_read(0.0))))
        reads.update(zip(watches.magazine_specs(1), (0xab0000, 1, 36)))
        for tick in (1000, 1007):
            d.load_in_a_lull(tick, reads, ORIGIN)
        assert sent == ["+0 " + weapons.LOAD] * presses, (left, loaded, more, sent)


@check
def loaded_after_all_else():
    """Check that the driver decides whether to reload after it acts, even when danger takes priority.
    A short reload press can cut short a long press of the same button in either order.
    By the time the driver checks whether to reload, it knows if the action uses a long press."""
    for danger in (False, True):
        d, done = fighter([])[0], []
        d.s.update(play=0.0, passed=[], max_tick=1000, moved_once=True, start_facing_settled=True, fixed=None)
        d.in_danger = lambda *_: done.append("danger") or danger
        d.level_goal = lambda *_: done.append("a control") or True
        d.load_in_a_lull = lambda *_: done.append("loads")
        d.play(9.0, 1004, {}, None, ORIGIN, AHEAD)
        assert done == (["danger", "loads"] if danger else ["danger", "a control", "loads"]), done


@check
def blade_strikes_by_the_button():
    """Check that with a blade in the hand the driver strikes an enemy at arm's length by the b-button and never pulls
    the trigger, in a fight or on the way. With a gun in the hand it picks the enemy to fire at in passing."""
    for away, blow in ((1.0, True), (3.0, False)):
        foe = Actor(3, 60, 3, (away, 0.0, 0.0), 2, 2.0)
        d, _, _ = fighter([foe])
        d.s.update(rounds=(0, 1), weapon=5, blades=[5])
        lines = [line for _, line in d.hands({"at_it": 0, "blows": 0, "bursts": 0}, 1000, ORIGIN, away, foe, True, True, 0)]
        assert ("press b-button 4t" in lines) == blow and not any("right-trigger" in line for line in lines), (away, lines)
        assert d.passing_target(1000, ORIGIN, {}) is None
        d.s.update(rounds=(40, 0), weapon=6)
        assert d.passing_target(1000, ORIGIN, {}) == foe


@check
def blade_kept_in_hand():
    """With a blade in the hand and two rounds in the gun the unit goes up to an enemy and does not step back from one, and
    a calm moment does not change the weapons. With three rounds the gun is the better one."""
    for left, stays in ((0, True), (2, True), (3, False)):
        d, _, _ = fighter([])
        d.s.update(CALM, rounds=(0, left), weapon=5, blades=[5])
        for away, up_to in ((4.0, 0.8 * d.o["melee"]), (2.0, 0.9)):
            foe = Actor(3, 60, 3, (away, 0.0, 0.0), 2, 2.0)
            assert d.for_a_blow({"harm": 0.8}, away, foe, ORIGIN, 3) == (up_to if stays else 0.0), (left, away)
        changed = []
        d.change_weapon = changed.append
        d.begin_take(1000, ORIGIN)
        assert changed == ([] if stays else [1000]), (left, changed)


@check
def weapon_gone_to():
    """Check how the driver picks up a weapon when both carried weapons are empty.
    It goes to the nearest weapon with enough ammunition and holds the action button.
    A change of weapon or a positive count of rounds in hand confirms the pickup.
    A new weapon counts as usable for 10 full bursts even if it reports no rounds.
    The count restarts when the driver detects damage to its target in a fight.
    After three failed attempts the driver ignores that weapon for a while.
    It skips the search on later levels. With plenty of ammunition it can still search for a weapon
    for the left hand."""
    there = LyingAbout(((1.5, 0.0, 0.0), 0, 4, 0.0, 0), ((3.0, 0.0, 0.0), 0, 40, 0.0, 0),
                       ((-6.0, 0.0, 0.0), 0, 0, 0.0, 1))
    for takes in (True, False):
        d, sent, logs = fighter([])
        d.memory = there.memory
        d.s.update(CALM, rounds=(0, 0), hit_at=700)
        d.look_for_weapons(1000, there.reads)
        assert d.take(1000, ORIGIN, AHEAD) and d.s["pending"]["target"] == (3.0, 0.0), (d.s["pending"], logs)
        assert d.s["pending"]["n"] == 40            # (ticks: the longest push toward a weapon)
        at, now = (2.9, 0.0, 0.0), 1100
        assert d.take(now, at, AHEAD) and sent[-1] == "+0 press x-button 30t", sent[-2:]
        if takes:
            d.s["weapon"] = 6
            assert not d.take(1141, at, AHEAD) and "a weapon taken" in logs[-1] and not d.dry(), logs[-1]
            d.s["fresh_bursts"] = 9
            assert not d.dry()
            d.s["fresh_bursts"] = 10
            assert d.dry()
        else:
            while d.s.get("take") and now < 3000:
                now += 50
                d.take(now, at, AHEAD)
            assert sum("x-button" in l for l in sent) == 3 and "no weapon taken" in logs[-1], (sent, logs[-1])
            for later, places in ((now + 1, [-6.0]), (1001 + weapons.FETCH_AGAIN, [3.0, -6.0])):
                d.look_for_weapons(later, there.reads)
                assert [q[0] for q, _ in d.s["weapons_lying"]] == places, (later, d.s["weapons_lying"])
    for more, looks in (({"rounds": (30, 0)}, True), ({"rounds": (61, 0)}, False), ({"rounds": (0, 9)}, False),
                        ({"rounds": (0, 0), "later": 112}, False), ({"rounds": (0, 0), "hit_at": 990}, True),
                        ({"rounds": (30, 0), "hit_at": 990}, False)):
        d, _, _ = fighter([])
        d.memory = there.memory
        d.s.update(dict(CALM, hit_at=700), **more)
        d.look_for_weapons(1000, there.reads)
        assert ("weapons_lying" in d.s) == looks, more


LYING, BESIDE = ((2.9, 0.1, 0.0), 900), (2.9, 0.0, 0.0)     # where a weapon was seen and when, and a place there


def near_a_weapon(rounds, **more):
    """A driver with so many rounds beside a weapon that lies there, unhurt, what it sends, and its log."""
    d, sent, log = fighter([])
    d.s.update(dict(CALM, rounds=rounds, weapons_lying=[LYING], hit_at=700), **more)
    return d, sent, log


@check
def weapon_behind_a_wall():
    """Check how the driver handles a wall on the way to a weapon.
    Two pushes in a row that each move the unit less than 0.2 horizontally count as a wall.
    The driver skips this check within 1.5 horizontal units of the weapon if no intermediate waypoint remains.
    On a straight walk the driver gives up and tries the next weapon.
    On a known route it skips one intermediate waypoint if any remain. Otherwise it ends the trip.
    At the next wall it ends the trip.
    It can try that route again after more than WALLED_AGAIN ticks.
    The driver puts off a trip to a weapon on the ground while a route out of cover remains.
    It can go to a known rack first."""
    behind, other = (4.0, 0.0, 0.0), (-5.0, 0.0, 0.0)
    d, _, log = near_a_weapon((0, 0), weapons_lying=[(behind, 900), (other, 900)])
    for tick, x, goes in ((1000, 0.0, True), (1050, 1.0, True), (1100, 1.05, True), (1150, 1.1, False)):
        assert d.take(tick, (x, 0.0, 0.0), AHEAD) == goes, (tick, log)
    assert "a wall before the weapon" in log[-1] and "take" not in d.s
    assert d.take(1160, (1.1, 0.0, 0.0), AHEAD) and d.s["take"]["place"] == other
    kept = {"t0": 1000, "place": other, "walks": 0, "tries": 0, "held": None, "via": [(3.0, 0.0, 0.0), (0.0, 3.0, 0.0)]}
    d, _, log = near_a_weapon((0, 0), weapons_lying=[], take=kept, arms={other: 1000}, arms_last=other)
    ticks = range(1000, 1250, 50)
    assert [d.take(tick, ORIGIN, AHEAD) for tick in ticks] == [True] * 4 + [False], log
    assert "a wall before the weapon" in log[-1] and "take" not in d.s and kept["skipped"] == (3.0, 0.0, 0.0)
    d.arms(ticks[-1] + weapons.WALLED_AGAIN, ORIGIN)
    assert other in d.s["arms"]
    d.arms(ticks[-1] + weapons.WALLED_AGAIN + 1, ORIGIN)
    assert other not in d.s["arms"]
    out = {"return": [(0.0, 3.0, 0.0)], "retreat_cover": True}
    for more, takes in ((out, False), (dict(out, retreat_cover=False), True), ({"retreat_cover": True}, True)):
        assert near_a_weapon((0, 0), **more)[0].take(1000, ORIGIN, AHEAD) == takes, more


@check
def weapons_at_equal_distances():
    """Check that the driver chooses the first of two equally close weapons.
    When the game tick falls below the trip's starting tick, the driver cancels the walk even if it starts no new trip."""
    first, second = (1.0, 0.0, 0.0), (-1.0, 0.0, 0.0)
    d, _, _ = near_a_weapon((0, 0), weapons_lying=[(first, 900), (second, 900)])
    assert d.take(1000, ORIGIN, AHEAD)
    assert d.s["take"]["place"] == first and d.s["pending"]["n"] == 17          # (ticks of a push over 1.0)
    d.s["rounds"] = (200, 10)
    assert not d.take(999, ORIGIN, AHEAD) and "take" not in d.s


@check
def second_weapon_is_changed():
    """Check that the driver replaces a dry second weapon when the first has few rounds left.
    The action button swaps the weapon in hand for the one on the ground, so the driver first takes the dry one into
    the hand. It does not go with many rounds in the first, some in the second or neither read, with the shield down,
    just after a hit, or with an enemy near on the same floor unless it is on the fifth level's platform.
    With both weapons dry it goes even with an enemy near."""
    for rounds, takes in (((30, 0), True), ((61, 0), False), ((30, 5), False), ((None, None), False)):
        d, sent, log = near_a_weapon(rounds)
        assert d.take(1000, BESIDE, AHEAD) == takes, rounds
        if takes:
            assert sent[-1] == "+0 press y-button 4t" and "the second weapon is dry" in log[-1], (sent, log)
            assert d.s["take"]["changed"] == 1000 and "swapped" not in d.s
            assert d.take(1030, BESIDE, AHEAD) and sent[-1] == "+0 press y-button 4t", sent
            d.s.update(rounds=(0, 30), weapon=6)
            assert d.take(1041, BESIDE, AHEAD) and sent[-1] == "+0 press x-button 30t", sent
            d.s.update(rounds=(0, 30), weapon=7)
            assert not d.take(1082, BESIDE, AHEAD) and "a weapon taken" in log[-1], log
            assert sum("y-button" in l for l in sent) == 1, sent
    for hurt in ({"vitality": Vitality(30.0, 70.0, 1.0, 0.4)}, {"hit_at": 900}):
        assert not near_a_weapon((30, 0), **hurt)[0].take(1000, BESIDE, AHEAD), hurt
    for rounds, up, takes in (((30, 0), 0.0, False), ((30, 0), 3.0, True), ((0, 0), 0.0, True)):
        d, _, _ = near_a_weapon(rounds, actors=[Actor(3, 60, 3, (BESIDE[0] + 6.0, BESIDE[1], BESIDE[2] + up), 0, 2.0)])
        assert d.take(1000, BESIDE, AHEAD) == takes, (rounds, up)


@check
def weapon_that_bursts_is_changed():
    """Check that on the fifth level's platform the driver replaces, once, a second weapon whose rounds burst.
    Such rounds harm whoever stands near, so it is not fired there. The driver takes a weapon from the ground
    however many rounds the first weapon has left, and is then due at its stand once more. It does not swap off the
    platform, with the bursting weapon in hand, or where no weapon bursts (-1)."""
    for more, takes in (({}, True), ({"on_deck": None}, False), ({"weapon": 9}, False), ({"bursting": -1}, False)):
        d, sent, log = near_a_weapon((96, 8), **dict({"bursting": 9, "on_deck": 500, "fronts": 3, "fronts_due": 3}, **more))
        assert d.take(1000, BESIDE, AHEAD) == takes and d.s["fronts_due"] == (4 if takes else 3), more
        if takes:
            assert sent[-1] == "+0 press y-button 4t" and "bursts" in log[-1], (sent, log)
            d.s.update(rounds=(8, 96), weapon=9)
            assert d.take(1041, BESIDE, AHEAD) and sent[-1] == "+0 press x-button 30t", sent
            d.s.update(rounds=(100, 96), weapon=7, weapons_lying=[LYING])
            assert not d.take(1082, BESIDE, AHEAD) and d.s["bursting"] == -1, log
            assert not d.take(1083, BESIDE, AHEAD), "a second one for nothing"


@check
def weapon_beside_an_edge():
    """Check that the driver leaves a weapon where the walk to it could end in a fall: past an edge of the third level,
    on the gangway to the seventh level's lift, 1.9 wide, beside it over the shaft, or on the lift from outside it.
    The third level's edge does not count on another level, nor the gangway for a weapon on a floor below it."""
    third = {"goal": level3.GOALS.index(35)}
    for at, place, more, takes in (
            ((48.5, -80.1, -2.0), (50.6, -81.1, -2.2), third, False),
            ((48.5, -80.1, -2.0), (50.6, -81.1, -2.2), dict(third, level=4), True),
            ((48.5, -80.1, -2.0), (47.5, -78.5, -2.0), third, True),
            ((0.4, 92.6, 52.0), (0.1, 88.8, 52.0), {"level": 7}, False),
            ((0.4, 92.6, 52.0), (-0.4, 90.0, 52.0), {"level": 7}, False),
            ((1.5, 91.0, 52.0), (-2.0, 87.4, 52.0), {"level": 7}, False),
            ((1.5, 91.0, 52.0), (-3.0, 85.5, 52.0), {"level": 7}, False),
            ((0.0, 83.0, 40.0), (-3.0, 80.5, 40.0), {"level": 7}, True),
            ((0.4, 92.6, 52.0), (0.4, 91.6, 52.0), {"level": 7}, True)):
        d, _, log = near_a_weapon((0, 0), **dict(more, weapons_lying=[(place, 900)]))
        assert d.take(1000, at, AHEAD) == takes, (place, more, log)


# ---- weapons that the level keeps, by the way's places to them

DOORWAY, RACK = (19.75, -45.49, -4.0), level3.RACK_17[-1]           # volume 17's, and its first rack


def near_the_racks(goal=41, **more):
    """A driver low on rounds on the way past volume 17's racks, what it sends, and its log."""
    d, sent, log = fighter([])
    framed(d).s.update(dict(CALM, goal=level3.GOALS.index(goal), rounds=(30, 0), weapons_lying=[]), **more)
    return d, sent, log


def choose_and_record_rack_route(d, tick, at):
    """Choose a rack and return the waypoints to it, or None if the driver chooses no rack.
    Both the starting position at and the returned waypoints use coordinates relative to the level's start.
    The driver records the chosen rack as visited."""
    way = d.arms(tick, in_world(d, at))
    return way and [d.frame(q) for q in way]


def same_horizontal_position(a, b):
    """Return True for positions less than 0.01 apart in the horizontal plane."""
    return math.dist(a[:2], b[:2]) < 0.01


@check
def racks_when():
    """Checks when the driver goes to a nearby weapon rack for more rounds. It stays away if just hit, short of shield,
    or more than 0.5 above or below the nearest waypoint. With both weapons dry,
    it can go with the shield half down after a quiet spell."""
    for more, at, takes in (({}, DOORWAY, True), ({"rounds": (170, 40)}, DOORWAY, False),
                            ({"hit_at": 950}, DOORWAY, False), ({"vitality": Vitality(30.0, 70.0, 1.0, 0.5)}, DOORWAY, False),
                            ({}, (28.6, -45.49, -4.0), False), ({}, (19.75, -45.49, -5.4), False),
                            ({"rounds": (0, 0), "vitality": Vitality(30.0, 70.0, 1.0, 0.5), "hit_at": 960}, DOORWAY, False),
                            ({"rounds": (0, 0), "vitality": Vitality(30.0, 70.0, 1.0, 0.5), "hit_at": 930}, DOORWAY, True)):
        d, _, log = near_the_racks(**more)
        assert d.take(1000, in_world(d, at), AHEAD) == takes, (more, at)
        assert ("rounds left: to the weapons kept at (+18.58 -42.70" in "".join(log)) == takes, log


@check
def rack_gone_to():
    """Check that the driver follows the waypoints to the rack and records the return route in reverse order.
    At the rack it switches to the empty weapon before pressing the action button."""
    d, sent, log = near_the_racks()
    tick, at, went = 1000, in_world(d, DOORWAY), []
    assert d.take(tick, at, AHEAD)
    while tick < 1400 and not any("x-button" in l for l in sent):
        if d.s.get("pending"):
            at = (tuple(d.s["pending"]["target"]) + at[2:])[:3]
            went.append(d.frame(at))
        tick += 45
        d.take(tick, at, AHEAD)
    assert len(went) == len(level3.RACK_17) and all(map(same_horizontal_position, went, level3.RACK_17)), went
    assert [l.split()[2] for l in sent if "button" in l] == ["y-button", "x-button"], sent
    d.s.update(rounds=(240, 30), weapon=8)
    assert not d.take(tick + 41, at, AHEAD) and "a weapon taken" in log[-1] and not d.s.get("take"), log
    back = [d.frame(q) for q in d.s["return"]]
    assert len(back) == 2 and all(map(same_horizontal_position, back, level3.RACK_17[1::-1])), back


@check
def rack_with_both_hands_full():
    """With a weapon in each hand and few rounds in them the unit goes to no rack: the button for the dry one on its
    back would put the left one down. Once both are empty it goes, and does not press that button."""
    both = objects.Make(True, False, None, True)
    d, _, _ = near_the_racks(rounds=(30, 0), left=both)
    at = in_world(d, DOORWAY)
    assert not d.take(1000, at, AHEAD) and not d.s.get("take"), d.s.get("take")
    d.s["rounds"] = 0, 0
    assert d.take(1000, at, AHEAD) and not d.s["take"]["spare"], d.s["take"]


@check
def rack_gone_to_again():
    """Checks that the driver retries a trip to a weapon rack if time runs out before it gets there.
    After two failed trips it avoids that rack unless both weapons are dry."""
    d, _, log = near_the_racks()
    at = in_world(d, DOORWAY)
    assert d.take(1000, at, AHEAD) and d.take(1950, at, AHEAD) and d.s["take"]["t0"] == 1950, d.s["take"]
    assert "30 rounds left: to the weapons kept at (+18.58 -42.70" in log[-1], log
    rack = d.s["take"]["place"]
    assert d.take(2900, at, AHEAD) and d.s["take"]["place"] != rack, d.s["take"]
    d.s.update(arms={}, rounds=(0, 0))
    assert same_horizontal_position(d.arms(2910, at)[-1], rack), "with both dry"


@check
def each_rack_once():
    """Check that the driver tries each rack once and can try again after a setback.
    From the far side of the doorway it chooses a route back through the door only when low on rounds."""
    d, _, _ = near_the_racks()
    far = (28.4, -56.9, -4.0)
    d.s["rounds"] = (0, 0)
    ways = [choose_and_record_rack_route(d, tick, far) for tick in range(1000, 1008)]
    assert len({tuple(way[-1]) for way in ways[:7]}) == 7 and ways[7] is None, ways
    assert all(same_horizontal_position(way[0], (27.0, -57.1)) for way in ways[:7]), ways
    d.s.update(arms={}, rounds=(100, 0))
    assert (choose_and_record_rack_route(d, 1010, far) is None and
            choose_and_record_rack_route(d, 1010, DOORWAY)), "a long way with rounds left"
    d, _, log = near_the_racks(rounds=(20, 30))
    rack = in_world(d, RACK)
    assert all(d.arms(tick, rack) for tick in range(3100, 3107)), d.s["arms"]
    assert not d.take(3110, rack, AHEAD) and d.take(990, rack, AHEAD), "again after a set back"


@check
def ways_between_the_racks():
    """Check that the driver goes straight from one rack to the next in the same row.
    From the last rack it follows the full route back along the row, even if it joins the row partway along."""
    d, _, log = near_the_racks(rounds=(20, 30), arms={RACK: 1000})
    assert d.take(3000, in_world(d, RACK), AHEAD) and "+18.50 -41.50" in log[-1], log
    d, _, _ = near_the_racks(arms={level3.NORTH_WEST_ROWS_17[0][-1]: 1000, level3.NORTH_WEST_ROWS_17[1][-1]: 1000})
    assert len(choose_and_record_rack_route(d, 1010, (18.5, -41.4, -4.0))) == 2
    back = [d.frame(q) for q in d.s["arms_back"]]
    assert len(back) == len(level3.NORTH_WEST_ROWS_17[2]) - 1, back
    assert all(map(same_horizontal_position, back, level3.NORTH_WEST_ROWS_17[2][-2::-1])), back


@check
def rack_route_from_the_middle():
    """A query returns the whole route. The trip joins at the closest waypoint and keeps the way back."""
    d, _, _ = near_the_racks()
    at = in_world(d, level3.RACK_17[1])
    route = d.arms(1000, at, only_ask=True)
    assert route == level3.RACK_17 and not d.s["arms"]
    assert d.arms(1000, at) == [d.world(q) for q in route[1:]]
    assert d.s["arms_back"] == [d.world(q) for q in route[1::-1]]


@check
def ways_to_the_racks():
    """Check the way to a rack from three places. From beyond the doorway it leads through the doorway, never through
    the wall to the other row. From the stair's head it leads round the corner. From farther on, before volume 40,
    it leads back to a rack as well."""
    way = choose_and_record_rack_route(near_the_racks()[0], 1000, (23.0, -45.5, -4.0))
    assert len(way) == 6 and same_horizontal_position(way[-1], RACK), way
    assert same_horizontal_position(way[0], level3.DOOR_17[0]), way
    assert same_horizontal_position(way[3], level3.RACK_17[0]), way
    way = choose_and_record_rack_route(near_the_racks()[0], 1000, (17.2, -49.3, -4.4))
    assert len(way) in (6, 7) and same_horizontal_position(way[-1], level3.SOUTH_ROWS_17[0][-1]), way
    assert any(same_horizontal_position(q, (16.7, -46.95)) for q in way), way
    assert len(choose_and_record_rack_route(near_the_racks(40)[0], 1000, (24.3, -50.6, -4.0))) in (9, 10)


@check
def one_definition_per_weapon():
    """Use the same weapon definition to count ammunition and to identify the weapon."""
    there = LyingAbout((ORIGIN, -3, 7, 0, 0))
    d, _, _ = fighter([])
    d.memory = there.memory
    with patch.object(d, "make_of", wraps=d.make_of) as lookup:
        [(place, left, make)] = d.weapons_lying(there.reads)
    lookup.assert_called_once_with(0xab0000, there.TABLE)
    assert place == ORIGIN and left == 7 and make.pairs


@check
def position_limits():
    """Check the two tests of a place against the world's limits. valid_place, for vehicles, actors and swarms, allows
    a coordinate at the limit itself. strictly_inside_world, for weapons on the ground and the centers of actors,
    does not. Both refuse a place that was not read."""
    assert not objects.valid_place(None) and not objects.strictly_inside_world(None)
    assert objects.valid_place((-1e5, 0, 1e5))
    assert not objects.strictly_inside_world((-1e5, 0, 1e5))
    assert objects.strictly_inside_world((99999, 0, -99999))
    for x in (math.nan, math.inf, -100001, 100001):
        assert not objects.valid_place((0, x, 0))


@check
def nearby_objects_in_order():
    """The log includes the nearest objects first and skips unreadable coordinates and other floors."""
    d, _, _ = fighter([])
    places = [(3, 0, 0), (math.nan, 0, 0), (0, 0, 5), (0, 2, 0), (1, 0, 0)]
    d.pool = lambda reads: [(i, True, objects.UNIT, i) for i in range(1, len(places) + 1)]

    def memory(at, size):
        """The record of the unit whose number is its address: its place, and the handle of what it sits in. Only the last
        one sits in something, in slot 0. The others have 0xffff there, which is no slot, whatever the upper half is."""
        raw = bytearray(size)
        struct.pack_into("<I", raw, objects.PARENT, 0xabcd0000 if at == len(places) else 0xabcdffff)
        struct.pack_into("<3f", raw, objects.PLACE, *places[at - 1])
        return raw

    d.memory = memory
    assert d.standing_by({}, ORIGIN) == "sort 0 (+0.00 +2.00 z+0.00); sort 0 (+3.00 +0.00 z+0.00)"
