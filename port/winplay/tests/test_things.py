"""Test how the player uses switches, a blade and vehicles to follow a way file.

Start with level_use for a lift switch and level_switch_on_way for a switch beside the route.
level_cut covers picking up a blade and striking objects. level_flight_flown covers boarding and flying.
level_vehicles checks what the player records about nearby vehicles."""

import struct

from winplay import geometry, memory
from winplay.player import arms, common, riding, scripts_read, switches, weapons
from winplay.tests.support import check, put_back
from winplay.tests.test_goals import way_text
from winplay.tests.worlds import (
    DEFAULT_BOXES, EYE_ABOVE_CENTRE, DeviceWorld, last_rows, level_report_text, stand_in_ways)
from winplay.tests.level_worlds import LevelWorld, answer_of, level_world_run
from winplay.tests.fight_worlds import (
    FAR, LOOSE_WEAPON_INDEX, ArmsWatcher, ArmsWorld, FightWatcher, FightWorld,
    RuleWatcher, RuleWorld, UnitWatcher, fire_world_run)


class HeldSwitchWorld(LevelWorld):
    """Record the first time the player holds the action button on target for six consecutive reads."""
    on_target_reads, used_at = 0, None

    def settle(self):
        self.on_target_reads = self.on_target_reads + 1 if self.pressed is not None and self.target_taken() else 0
        if self.used_at is None and self.on_target_reads >= 6:
            self.used_at = self.t


@check
def level_use():
    """A way file's "use" line. The wait is for a shaft under a lift; the unit stands on the platform at the way's end, steps
    up to the switch, looks at it, holds the action button, and is carried down. Without the line nothing in reach of it
    brings the unit there; a switch that does nothing is let go after so many presses, the other one tried."""
    # Losing the target for one read restarts the six-read hold.
    switch = HeldSwitchWorld([0.0, 0.0, 1.6], {}, ())
    switch.pressed = 1
    switch.target_taken = lambda: switch.t != 6
    for second in range(1, 14):
        switch.t = second
        switch.settle()
        assert switch.used_at == (None if second < 12 else 12), (second, switch.used_at)

    class LiftWorld(HeldSwitchWorld):
        """LevelWorld with the control at CENTRE as a lift's switch: held for 6 reads it lets the platform down."""
        def __init__(self, *a, **k):
            super().__init__(*a, **k)
            self.centre, self.radius, self.front = [4.0, 0.0, 1.5], 0.3, 180.0
            self.pitch = 40.0

        def settle(self):
            super().settle()
            if self.used_at is not None and self.eye[2] > -6.0:
                self.eye[2] -= 0.5 * self.FRAME

    boxes = {9: ((3.0, 0.0, -4.0), 0.0, (3.0, 3.0, 7.0), common.VOLUME_NONE)}
    places = [[1.0, 0.0, 0.0], [2.0, 0.0, 0.0], [2.9, 0.0, 0.0]]
    ways = stand_in_ways({9: places}, start=(0.0, 0.0, 1.0, 0.0))

    def go(limit, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=LiftWorld, ways=dict(ways, **more))
        return w, a.level
    w, lv = go(120.0, uses={9: [[4.0, 0.0, 0.5]]})
    used = lv.hop.get("uses") or lv.summary()["hops"][0]["uses"]
    assert [q[0] for q in w.passed] == [9] and used["presses"] <= 2 and w.used_at is not None, (w.passed, used, w.eye)
    w2, _ = go(120.0)
    assert not w2.passed and w2.used_at is None, (w2.passed, w2.used_at)
    # the first of two does nothing: the second after USE_TRIES presses
    w3, lv3 = go(200.0, uses={9: [[2.9, 1.0, 0.5], [4.0, 0.0, 0.5]]})
    used3 = lv3.summary()["hops"][0]["uses"]
    assert [q[0] for q in w3.passed] == [9] and switches.USE_TRIES < used3["presses"] <= switches.USE_TRIES + 2, (w3.passed, used3)
    # one out of reach is nobody's
    w4, lv4 = go(90.0, uses={9: [[8.0, 0.0, 0.5]]})
    assert not w4.passed and "uses" not in lv4.summary()["hops"][0], w4.passed
    parsed = way_text("level 30\nstart 0 0 1 0\nuse 9 1 2 3\nuse 9 4 5 6\n", "way.txt")
    assert parsed["uses"] == {9: [[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]]}
    return "the lift set going at %.0f s with %d press, the wait passed at %.0f s; without the line not in 120 s; the second of " \
        "two switches after %d presses" % (w.used_at, used["presses"], w.passed[0][1], used3["presses"])


@check
def level_switch_on_way():
    """A way file's "press" line: a switch beside the way opens what lies across it. The unit stops at the way's place
    nearest to the switch, uses it until something near it has moved, once, and walks on; without the line the way stays
    shut. The line belongs to a way that leads into the one walked, too. A switch that moves nothing is used USE_TRIES
    times, and the report has that number."""
    class SwitchWorld(HeldSwitchWorld):
        """LevelWorld with a wall at x 5 that the control at 2.0 1.1 takes away: held for 6 reads, its arm swings."""
        def __init__(self, *a, **k):
            super().__init__(*a, **k)
            self.centre, self.radius, self.front = [2.0, 1.1, 1.5], 0.3, -90.0

        def settle(self):
            super().settle()
            if (self.used_at is None or self.t < self.used_at + 3.0) and self.eye[0] > 5.0:
                self.eye[0] = 5.0

    class SwitchWatcher(UnitWatcher):
        """UnitWatcher with a machine (60) beside the switch and one far off (61) that moves all the while."""
        def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
            if common.OBJECT_MACHINE not in types:
                return []
            return [(index, common.OBJECT_MACHINE, self.object_address(index)) for index in (60, 61)]

        def read_at(self, address, size):
            w, at = self.world, common.MACHINE_AT
            index, offset = self.split_address(address)
            if index < 60:
                return UnitWatcher.read_at(self, address, size)
            if index not in (60, 61) or offset:
                return None
            raw = bytearray(size)
            struct.pack_into("<3f", raw, at["centre"], *((3.0, 1.5, 1.0) if index == 60 else (40.0, 0.0, 1.0)))
            struct.pack_into("<f", raw, at["open"], w.t if index == 61 else 0.0 if w.used_at is None else
                             min(1.0, (w.t - w.used_at) / 3.0))
            return bytes(raw)
    SwitchWorld.watcher_class = SwitchWatcher
    SwitchWorld.body = SwitchWorld.shield = 1.0
    SwitchWorld.foe, SwitchWorld.foe_until = [90.0, 90.0, 1.0], -1.0
    boxes = {9: ((8.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)}
    places = [[1.0, 0.0, 0.0], [2.0, 0.2, 0.0], [3.5, 0.0, 0.0], [6.0, 0.0, 0.0], [8.0, 0.0, 0.0]]
    ways = stand_in_ways({9: places}, start=(0.0, 0.0, 1.0, 0.0))

    class DeadSwitchWorld(SwitchWorld):
        """SwitchWorld with a switch that does nothing."""
        def settle(self):
            SwitchWorld.settle(self)
            self.used_at = None

    def go(limit, kind=SwitchWorld, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=kind, cell=0, fine=0, ways=dict(ways, **more))
        return w, a.level
    w, lv = go(120.0, presses={9: [[2.0, 1.1, 0.5]]})
    s = lv.summary()["switches"]
    assert [q[0] for q in w.passed] == [9] and w.used_at and len(s) == 1 and 1 <= s[0]["presses"] <= 3 and s[0]["moved"] == [60], (
        w.passed, w.used_at, s, last_rows(lv))
    text = level_report_text(lv.summary(), lv.rows)
    assert "The switch beside the way to volume 9, at 2.0 1.1 0.5" in text and "it moved object 60" in text, text
    w2, lv2 = go(120.0)
    assert not w2.passed and w2.used_at is None and not lv2.summary()["switches"], (w2.passed, w2.used_at)
    # the way in two pieces, the switch beside the first of them
    w3, lv3 = go(120.0, ways={7: places[:3], 9: places[2:]}, presses={7: [[2.0, 1.1, 0.5]]})
    assert [q[0] for q in w3.passed] == [9] and [n["moved"] for n in lv3.summary()["switches"]] == [[60]], (
        w3.passed, lv3.summary()["switches"])
    w4, lv4 = go(120.0, kind=DeadSwitchWorld, presses={9: [[2.0, 1.1, 0.5]]})
    s4, told = lv4.summary()["switches"], "\n".join(q["what"] for q in lv4.rows)
    assert not w4.passed and [(n["presses"], n["moved"]) for n in s4] == [(switches.USE_TRIES, [])], (w4.passed, s4)
    assert "used %d times: nothing near it has moved" % switches.USE_TRIES in told, told[-1500:]
    return "used at %.0f s with %d press%s, passed at %.0f s; without the line not in 120 s" % (
        w.used_at, s[0]["presses"], "" if s[0]["presses"] == 1 else "es", w.passed[0][1])


class CutWorld(ArmsWorld):
    """ArmsWorld with two things that hang there, the named objects 380 and 379, struck at the marks 91 and 92 by weapon 12
    alone; script global 31 tells from 40 s on that it is time."""

    def __init__(self, *a, **k):
        ArmsWorld.__init__(self, *a, **k)
        self.hung, self.struck_at = {380: 1.0, 379: 1.0}, {91: [3.0, -3.5, 1.8], 92: [-2.5, -4.0, 1.8]}
        self.flags, self.was_struck, self.first_blow = {31: 0}, False, None

    def read(self):
        ArmsWorld.read(self)
        if self.t >= 40.0:
            self.flags[31] = 1
        on = self.pressed is not None and self.buttons.get(self.pressed) == "right-trigger"
        if on and not self.was_struck and self.held_weapons[self.slot][0] == LOOSE_WEAPON_INDEX:
            for thing, mark in ((380, 91), (379, 92)):
                if geometry.flat(self.unit(), self.struck_at[mark]) <= 1.3 and \
                        abs(geometry.off(self.yaw, geometry.bearing(self.eye, self.struck_at[mark]))) <= 30.0:
                    self.first_blow = self.first_blow or self.t
                    self.hung[thing] = max(0.0, self.hung[thing] - 0.4)
        self.was_struck = on


class CutWatcher(ArmsWatcher):
    """ArmsWatcher that reads the two things and their marks, and weapon 12 as of a kind of its own."""

    def named_object(self, name):
        index = {380: 40, 379: 41, 91: 42, 92: 43}.get(name)
        return self.object_address(index) if index is not None else None

    def value(self, spec):
        return self.world.flags[31] if spec[0] == scripts_read.script_global_spec(31) else ArmsWatcher.value(self, spec)

    def read_at(self, address, size):
        w = self.world
        idx, at = self.split_address(address)
        if idx in (40, 41) and at == common.OBJECT_VITALITY:
            return struct.pack("<4f", 1.0, 0.0, w.hung[380 if idx == 40 else 379], 0.0)
        if idx in (42, 43) and at == memory.UNIT_CENTRE:
            return struct.pack("<3f", *w.struck_at[91 if idx == 42 else 92])
        if at == 0 and 10 <= idx <= LOOSE_WEAPON_INDEX:
            return struct.pack("<i", 0x7000 + (4 if idx == LOOSE_WEAPON_INDEX else 1))
        if idx < 10 or at == arms.WEAPON_ROUNDS or idx == LOOSE_WEAPON_INDEX:
            return ArmsWatcher.read_at(self, address, size)
        return None

    def record(self, group, handle):
        return None


CUT_LINES = {"cuts": {9: {"tests": [(31, "is", 1)], "things": [(380, 91), (379, 92)]}}, "blades": {9: [[1.0, 2.5, 0.0]]}}


def cut_run(lines, kind=CutWorld, limit=260.0, **kw):
    """Run a CutWorld, or a world of KIND, where a blade lies about, with a way file of these LINES.
    Return the world and the level answer."""
    ways = dict(stand_in_ways({}, file="a way"), **lines)
    return fire_world_run(watcher=CutWatcher, kind=kind, foe_until=-1.0, foe=FAR, fight=True, limit=limit,
                          rounds=((0, 0), (30, 0)), lying=[[1.0, 2.5, 1.0], [30, 90]], ways=ways, **kw)


@check
def level_cut():
    """A way file's "cut" and "blade" lines: two things hang there that only a blade takes anything from. The unit takes the
    blade that lies at the line's place in place of its empty weapon, goes to each and strikes until it is gone, and only
    then to the waits; not before a script global tells that it is time, and not at all without the lines."""
    w, lv = cut_run(CUT_LINES)
    s = lv.summary()["struck down"]
    assert [n["object"] for n in s] == [380, 379] and all(n["gone"] and n["strokes"] >= 3 for n in s) and w.first_blow > 40.0 and \
        [q[0] for q in w.passed] == [9, 12], (s, w.hung, w.first_blow, w.passed, last_rows(lv, 14))
    text = level_report_text(lv.summary(), lv.rows)
    assert "Object 380, struck at with a blade" in text and "down at" in text, text
    w2, lv2 = cut_run({})
    assert w2.hung == {380: 1.0, 379: 1.0} and not lv2.summary()["struck down"], (w2.hung, lv2.summary()["struck down"])
    return "both down at %.0f s with %d strokes; without the lines never" % (s[-1]["gone"], sum(n["strokes"] for n in s))


@check
def level_cut_set_back():
    """With no script waiting for anything a set back is seen all the same, and the way walked before it is not gone on with."""
    class NoWaitWorld(CutWorld):
        def __init__(self, start, boxes, waits, **k):
            CutWorld.__init__(self, start, boxes, (), **k)
    w, lv = cut_run(CUT_LINES, kind=NoWaitWorld, limit=200.0, back_at=48.0)
    assert w.backs == 1 and len(lv.backs) == 1 and abs(lv.backs[0]["run second"] - 48.0) < 3.0 and not lv.passed and \
        not any(w.hung.values()), (w.backs, lv.backs, w.hung, last_rows(lv))


def check_bad_way_lines(*examples):
    """Require the way file reader to reject each malformed example with ValueError."""
    for bad in examples:
        try:
            way_text(bad, "way.txt")
        except ValueError:
            continue
        raise AssertionError("taken: %r" % bad)


@check
def cut_lines():
    """Check how the reader accepts "cut" and "blade" lines and rejects a cut without a blade.
    With several listed places, a weapon counts as a blade only if its kind appears at two or more of them.
    This excludes a gun dropped beside just one place. With one listed place, the weapon there counts."""
    got = way_text("level 7\ncut 9 global 31 is 1 380/91 379/92\nblade 9 1.0 2.5 0.0\n", "way.txt")
    assert {k: got[k] for k in CUT_LINES} == CUT_LINES, got
    check_bad_way_lines("cut 9 380/91\n", "cut 9 380\nblade 9 1 2 0\n", "cut 9 global 31 380/91\nblade 9 1 2 0\n")
    three = [[0.0, 0.0, 0.0], [9.0, 0.0, 0.0], [0.0, 9.0, 0.0]]
    lie = [("blade", 1, [0.1, 0.0, 0.0]), ("blade", 2, [9.0, 0.2, 0.0]), ("gun", 3, [0.0, 8.5, 0.0]), ("gun", 4, [4.0, 4.0, 0.0])]
    for about, places, kinds in ((lie, three, {"blade"}), (lie, three[2:], {"gun"}), (lie, [], set()), ([], three, set())):
        assert weapons.blade_kinds(about, places) == kinds, (places, kinds)


class FlyWorld(RuleWorld):
    """RuleWorld with a vehicle (40) at 4.0 3.0, facing along x; the action button, held within 1.1 of its middle with
    the view on it, puts the unit in, and again takes it out. In it the move stick ahead flies where the view points."""
    AT, SPEED_AIR = [4.0, 3.0, 1.0], 6.0

    def __init__(self, *a, **k):
        RuleWorld.__init__(self, *a, **dict(k, circle=0.0, foe_until=-1.0))
        self.car, self.inside_car, self.taken, self.left_car, self.held_for, self.done = list(self.AT), False, None, None, 0, False

    def read(self):
        was = list(self.eye)
        RuleWorld.read(self)
        if self.inside_car:
            ahead, d = self.sticks["left"][1], self.direction()
            self.car = [c + x * ahead * self.SPEED_AIR * self.FRAME for c, x in zip(self.car, d)]
            self.car[2] = max(1.0, self.car[2])
            self.eye = [self.car[0], self.car[1], self.car[2] + EYE_ABOVE_CENTRE]
        elif self.eye[0] > 8.0 and was[0] <= 8.0 and self.left_car is None:
            self.eye[0] = 8.0           # (a cliff: nobody goes on from there on foot)
        if not self.inside_car and self.left_car is not None and self.eye[2] > 1.6:
            self.eye[2] = max(1.6, self.eye[2] - 3.0 * self.FRAME)
        self.held_for = self.held_for + 1 if self.pressed is not None else 0
        self.done = self.done and self.held_for > 0
        if self.held_for >= 6 and not self.done:
            if self.inside_car:
                self.done, self.inside_car, self.left_car = True, False, self.t
            elif geometry.flat(self.eye, self.car) <= 1.1 and abs(geometry.off(self.yaw, geometry.bearing(self.eye, self.car))) <= 25.0:
                self.done, self.inside_car, self.taken = True, True, self.t


class FlyWatcher(RuleWatcher):
    """RuleWatcher with the vehicle, and three nobody can take: one driven (41), a wreck (42), one on its back (43)."""
    VEHICLE_INDEX, DRIVER_INDEX = 40, 50
    DRIVEN, WRECK, OVERTURNED = 41, 42, 43
    VEHICLES = (VEHICLE_INDEX, DRIVEN, WRECK, OVERTURNED)
    VEHICLE_HANDLE = 0x10000 | VEHICLE_INDEX
    DRIVER_HANDLE = 0x10000 | DRIVER_INDEX
    THINGS = {DRIVEN: [2.5, 3.0, 1.0], WRECK: [3.0, 2.2, 1.0], OVERTURNED: [3.0, 3.8, 1.0]}

    def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
        objects = RuleWatcher.objects(self, types, most) if riding.OBJECT_BIPED in types else []
        if riding.OBJECT_VEHICLE in types:
            objects = objects + [(k, riding.OBJECT_VEHICLE, self.object_address(k)) for k in self.VEHICLES]
        return objects

    def object_type(self, handle):
        return riding.OBJECT_VEHICLE if (handle & 0xffff) in self.VEHICLES else riding.OBJECT_BIPED

    def read_at(self, address, size):
        w = self.world
        idx, at = self.split_address(address)
        if idx == 1 and at == common.OBJECT_PARENT:
            return struct.pack("<i", self.VEHICLE_HANDLE if w.inside_car else -1)
        if at == riding.UNIT_SEAT:
            return struct.pack("<h", 0)
        if idx == self.DRIVER_INDEX:
            return struct.pack("<i", -1)            # (the driver of 41 has no sibling)
        if idx not in self.VEHICLES:
            return RuleWatcher.read_at(self, address, size)
        raw = bytearray(riding.VEHICLE_READ_SIZE)
        struct.pack_into("<2i", raw, riding.FIRST_CHILD, self.DRIVER_HANDLE if idx == self.DRIVEN else -1, -1)
        struct.pack_into("<3f", raw, memory.UNIT_CENTRE, *(w.car if idx == self.VEHICLE_INDEX else self.THINGS[idx]))
        struct.pack_into("<3f", raw, riding.VEHICLE_FACING, 1.0, 0.0, 0.0)
        struct.pack_into("<3f", raw, riding.VEHICLE_UP, 0.0, 0.0, -1.0 if idx == self.OVERTURNED else 1.0)
        if idx == self.WRECK:
            raw[riding.VEHICLE_WRECK[0]] |= riding.VEHICLE_WRECK[1]
        return bytes(raw[at:at + size])


FLY_BOXES = {9: ((40.0, 0.0, 12.0), 0.0, (16.0, 6.0, 6.0), common.VOLUME_NONE),
             12: ((60.0, 4.0, 0.8), 0.0, (1.5, 1.5, 2.0), common.VOLUME_NONE)}
FLY_LINES = "level 30\nstart 0 0 1 0\nway 9 1 0 0 2 1 0\nonce 9 12\nboard 9 4 3 0\n" \
            "fly 9 6 3 4 20 0 11 40 0 11 52 0 10 60 0 0.5\nway 12 60 0 0 60 2 0 60 4 0\n"


def fly(kind, ways, boxes, limit=150.0):
    """Run the flight test in KIND's world for LIMIT seconds and return the world and the level answer.
    Each frame takes 0.05 seconds. The harness samples the world every 0.1 seconds."""
    with put_back(DeviceWorld):
        DeviceWorld.FRAME = 0.05
        return fire_world_run(watcher=FlyWatcher, kind=kind, ways=ways, boxes=boxes, fight=True, limit=limit, read_every=0.1)


@check
def level_flight_lines():
    """Checks that the way file reader accepts "or", "press", "once", "board" and "fly" lines and rejects
    a "fly" without a "board" and an "or" without a way."""
    ways = way_text(FLY_LINES + "or 9 1 1 0 0 3 0 0\npress 9 1 1 0\n", "way.txt")
    assert ways["once"] == {9, 12} and ways["ors"] == {9: [[[1.0, 0.0, 0.0], [3.0, 0.0, 0.0]]]} and \
        ways["presses"] == {9: [[1.0, 1.0, 0.0]]} and ways["boards"][9] == [[4.0, 3.0, 0.0]] and len(ways["flies"][9]) == 5, ways
    check_bad_way_lines("fly 9 1 2 3\n", "or 9 1 1 2 3\n")
    return "5 kinds of line"


@check
def level_flight_flown():
    """Checks that the unit follows a way file's "board" and "fly" lines over a cliff to a volume in the air.
    It stays aboard until the wait passes, then gets out and goes on foot. It leaves occupied vehicles, wrecks
    and overturned vehicles alone."""
    # Diving at floor height still moves the vehicle forward.
    low = FlyWorld([0.0, 0.0, 1.6], {}, ())
    low.inside_car, low.pitch, low.sticks["left"] = True, -45.0, (0.0, 1.0)
    low.read()
    assert low.car[0] > low.AT[0] and low.car[2] == 1.0, low.car

    w, lv = fly(FlyWorld, way_text(FLY_LINES, "way.txt"), FLY_BOXES)
    told = [q["what"] for q in lv.rows]
    s = lv.summary()
    assert w.taken and [q[0] for q in w.passed] == [9, 12] and w.left_car > w.passed[0][1], (
        w.taken, w.passed, w.left_car, w.eye, s["flights"], told[-15:])
    assert [n["volume"] for n in s["flights"]] == [9] and s["flights"][0]["to"] and s["flights"][0]["seat"] == 0, s["flights"]
    assert any("object 40 at" in q for q in told) and not any("object 4%d at" % k in q for k in (1, 2, 3) for q in told), told
    assert "In a vehicle's seat 0 from" in level_report_text(s, lv.rows)
    return "in the seat at %.0f s, the first wait passed in the air at %.0f s, out at %.0f s, the next on foot at %.0f s" % (
        w.taken, w.passed[0][1], w.left_car, w.passed[1][1])


@check
def level_flight_none():
    """Check that without "board" and "fly" lines the unit stays on foot and passes neither wait."""
    w, _ = fly(FlyWorld, dict(way_text(FLY_LINES, "way.txt"), flies={}, boards={}), FLY_BOXES, 100.0)
    assert w.taken is None and not w.passed, (w.taken, w.passed)


class LaterWorld(FlyWorld):
    def threads(self):
        keep = self.waits
        if keep and keep[0] == 12 and self.taken is None:
            self.waits = []
        got = FlyWorld.threads(self)
        self.waits = keep
        return got


def later_ways():
    """Return the way file rules that lead the player from volume 9 to the flight for volume 12.
    LaterWorld hides the wait for volume 12 until the player boards."""
    ways = way_text(FLY_LINES, "way.txt")
    return dict(ways, goals=[[9], [12]], once={9}, onwards={9: (12, 0.0)}, boards={12: ways["boards"][9]}, flies={12: ways["flies"][9]},
                ways={9: [[1.0, 0.0, 0.0], [2.0, 1.0, 0.0]], 12: [[2.0, 1.0, 0.0], [2.6, 1.0, 0.0]]})


LATER_BOXES = {9: ((2.0, 1.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE), 12: FLY_BOXES[9]}


@check
def level_flight_unasked():
    """Check that without the "onward" line the player passes volume 9 and never boards.
    The script does not ask for volume 12 until the player boards."""
    z, _ = fly(LaterWorld, dict(later_ways(), onwards={}), LATER_BOXES, 100.0)
    assert [q[0] for q in z.passed] == [9] and z.taken is None, (z.taken, z.passed)


def check_flight_edges(answer):
    """Check which steps back are safe beside a marked edge.
    Also check that edge_holes() gives the avoided places of a volume with an "edges" line only while the unit
    goes for that volume."""
    ways, track, before = answer.ways, answer.track, answer.passed
    answer.track = [{"at": [float(k), 0.0, 1.0]} for k in range(5)]
    answer.passed = []
    answer.target, answer.kept, spot = (77, 9), None, [4.0, 0.0, 1.0]
    got = [answer.footing(spot, 90.0, 1.0)]
    answer.ways = dict(ways, edges={9}, ways={9: [[4.0, 0.0, 0.0], [4.0, -3.0, 0.0]]})
    got += [answer.footing(spot, d, 1.0) for d in (90.0, 180.0, 0.0, -90.0)]
    answer.target = (77, 12)
    got.append(answer.footing(spot, 90.0, 1.0))
    assert answer.frame is not None and got == [True, False, True, False, True, True], (got, answer.frame)
    answer.ways["avoid"] = {9: [(5.0, 2.0, 1.0)], 12: [(8.0, 2.0, 1.0)]}
    assert answer.edge_holes() == [], answer.edge_holes()
    answer.target = (77, 9)
    assert len(answer.edge_holes()) == 1 and answer.edge_holes()[0][2] == 1.0, answer.edge_holes()
    answer.ways, answer.track, answer.target, answer.passed = ways, track, None, before


def check_flight_goals(answer):
    """Check that a goal is skipped once its script global says that the story has passed it.
    A global that cannot be read skips nothing."""
    before, ways, value = answer.passed, answer.ways, answer.watch_value
    answer.passed = []
    answer.ways = dict(ways, overs={9: {"tests": [(23, "is", 1)], "most": 900.0}})
    for told, left in ((1, [(77, 12)]), (0, [(77, 9), (77, 12)]), (None, [(77, 9), (77, 12)])):
        answer.watch_value = lambda spec: told
        assert answer.goal_waits([(77, 9), (77, 12)]) == left, (told, left)
    answer.passed, answer.ways, answer.watch_value = before, ways, value


def check_flight_waits(answer):
    """Check when the unit stays by the vehicles while it waits for a flight."""
    ways, before = answer.ways, answer.passed
    early, flown = answer.early, answer.flown
    answer.early, answer.flown = {}, set()
    got = [answer.flight_waited()]
    for answer.early, answer.flown in (({(77, 12): {"to": None}}, set()), ({(77, 12): {"to": 5.0}}, set()),
                               ({(77, 12): {"to": None}}, {12}), ({(77, 9): {"to": None}}, set())):
        got.append(answer.flight_waited())
    assert got == [False, True, False, False, False], got
    # (and so with no script asking for it yet: the goal after the last one passed, or after the one in whose box the unit stands)
    answer.early, answer.flown = {}, set()
    value, at, box = answer.watch_value, answer.unit_at, answer.read_box(9)
    answer.ways, got = dict(ways, afters={12: {"tests": [(33, "not", 0)], "most": 900.0}}), []
    inside = geometry.volume_centre(*[box["volume " + k] for k in ("position", "forward", "up", "extents")])
    for told, answer.passed, answer.unit_at in ((0, [(77, 9)], inside), (1, [(77, 9)], inside),
                                                (0, [(77, 12)], inside), (0, [], inside), (0, [], [900.0, 900.0, 0.0])):
        answer.watch_value = lambda spec: told if spec == scripts_read.script_global_spec(33) else value(spec)
        got.append(answer.flight_waited())
    answer.early, answer.flown, answer.watch_value = early, flown, value
    answer.unit_at, answer.ways, answer.passed = at, ways, before
    assert got == [True, False, False, True, False], (got, answer.goals())


@check
def level_flight_onward():
    """A volume in the air that the scripts wait for only once the player sits in a vehicle: an "onward" line leads to it. And
    what such a level's goals ask of the unit: which waits it still goes for, and when it stays by the vehicles."""
    world, answer = fly(LaterWorld, later_ways(), LATER_BOXES)
    assert [q[0] for q in world.passed] == [9, 12] and \
        world.passed[0][1] < world.taken < world.passed[1][1] < world.left_car, (
            world.taken, world.passed, world.left_car, world.eye, answer.summary()["flights"],
            last_rows(answer, 15))
    # and a volume of a "once" line is not gone for again, whichever script asks
    remaining = answer.goal_waits([(77, 9), (77, 12)])
    assert (77, 9) not in remaining and (77, 12) in remaining, answer.passed
    # (nor one before a goal that has passed, in a run that began after it)
    answer.passed, before = [(77, 12)], answer.passed
    assert (77, 9) not in answer.goal_waits([(77, 9), (77, 12)]), (answer.goals(), answer.passed)
    answer.passed = []
    assert answer.goal_waits([(77, 9), (77, 12)]) == [(77, 9), (77, 12)], (answer.goals(), answer.passed)
    answer.passed = before
    check_flight_edges(answer)
    check_flight_goals(answer)
    check_flight_waits(answer)


@check
def level_vehicles():
    """Each vehicle near the unit is kept once, as first read: its place, whether anybody sits in it (its children in the
    object list), whether it is a wreck or closed to the player; one further off is not, until the unit is near; and the
    report tells how many could be driven."""
    def raw(child=0xffff, wreck=False, closed=False):
        got = bytearray(riding.VEHICLE_READ_SIZE)
        struct.pack_into("<I", got, 0, 0xe0000030)
        struct.pack_into("<Ii", got, riding.FIRST_CHILD, 0xffff0000 | child, -1)  # no parent
        struct.pack_into("<3f", got, riding.VEHICLE_UP, 0.0, 0.0, 1.0)
        for flag, (offset, mask) in ((wreck, riding.VEHICLE_WRECK), (closed, riding.VEHICLE_CLOSED)):
            if flag:
                got[offset] |= mask
        return bytes(got)
    things = {10: raw(), 11: raw(child=20), 12: raw(wreck=True), 13: raw(closed=True), 14: raw()}

    class Pool:
        def objects(self, types=memory.OBJECT_UNIT_TYPES, most=0):
            vehicles = [(i, riding.OBJECT_VEHICLE, i << 16) for i in things if riding.OBJECT_VEHICLE in types]
            driver = [(21, riding.OBJECT_BIPED, 21 << 16)] if riding.OBJECT_BIPED in types else []
            return vehicles + driver

        def object_address(self, handle):
            return (handle & 0xffff) << 16

        def read_at(self, address, size):
            i, at = address >> 16, address & 0xffff
            if at == riding.NEXT_CHILD:
                # (a weapon rides first, then the driver, then nothing)
                return struct.pack("<I", {20: 0xffff0015}.get(i, 0xffffffff))
            return things.get(i) if size == riding.VEHICLE_READ_SIZE else None
    w = FightWorld([0.0, 0.0, 1.6], {9: DEFAULT_BOXES[9]}, (9,))
    lv = answer_of(w, FightWatcher)
    seen = lambda i, d: {"index": i, "kind": riding.OBJECT_VEHICLE, "distance": d, "height": 0.5,
                         "at": [d, 0.0, 1.0], "peace": True}
    lv.others = [seen(i, 5.0 * (i - 9)) for i in (10, 11, 12, 13)] + [
        seen(14, 60.0), dict(seen(15, 3.0), kind=riding.OBJECT_BIPED)]
    lv.note_vehicles(Pool(), 10.0)
    lv.others = [seen(10, 30.0), seen(14, 20.0)]
    lv.note_vehicles(Pool(), 20.0)
    got = lv.summary()["vehicles"]
    assert [(v["index"], v["run second"], v["away"], v["sit in it"], v["wreck"], v["closed"]) for v in got] == [
        (10, 10.0, 5.0, 0, False, False), (11, 10.0, 10.0, 1, False, False), (12, 10.0, 15.0, 0, True, False),
        (13, 10.0, 20.0, 0, False, True), (14, 20.0, 20.0, 0, False, False)], got
    text = level_report_text(lv.summary(), [])
    assert "Vehicles within 40 of the unit: 5, of them 2 that nobody sat in" in text and "1 in it" in text, text
    return "5 vehicles, 2 of them free"
