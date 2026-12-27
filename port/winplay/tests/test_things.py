"""Test how the player uses switches, a blade and vehicles to follow a way file.

Start with level_use for a lift switch and level_switch_on_way for a switch beside the route.
level_cut covers picking up a blade and striking objects. level_flight_flown covers boarding and flying.
level_vehicles checks what the player records about nearby vehicles."""

import os
import struct

from winplay import geometry, memory, player_report
from winplay.player import arms, common, riding, scripts_read, switches, way_files, weapons
from winplay.tests.support import check, put_back, scratch_folder
from winplay.tests.worlds import DeviceWorld
from winplay.tests.level_worlds import LevelWorld, answer_of, level_world_run
from winplay.tests.fight_worlds import (
    ArmsWatcher, ArmsWorld, FightWatcher, FightWorld, RuleWatcher, RuleWorld, UnitWatcher, fire_world_run)


@check
def level_use():
    """A way file's "use" line. The wait is for a shaft under a lift; the unit stands on the platform at the way's end, steps
    up to the switch, looks at it, holds the action button, and is carried down. Without the line nothing in reach of it
    brings the unit there; a switch that does nothing is let go after so many presses, the other one tried."""
    class LiftWorld(LevelWorld):
        """LevelWorld with the control at CENTRE as a lift's switch: held for 6 reads it lets the platform down."""
        def __init__(self, *a, **k):
            LevelWorld.__init__(self, *a, **k)
            self.centre, self.radius, self.front = [4.0, 0.0, 1.5], 0.3, 180.0
            self.pitch, self.began, self.over = 40.0, None, 0

        def settle(self):
            # (this world's volumes keep a box's place under the control's position's name)
            self.over = self.over + 1 if self.pressed is not None and self.target_taken() else 0
            if self.began is None and self.over >= 6:
                self.began = self.t
            if self.began is not None and self.eye[2] > -6.0:
                self.eye[2] -= 0.5 * self.FRAME

    boxes = {9: ((3.0, 0.0, -4.0), 0.0, (3.0, 3.0, 7.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "holds": {}, "avoid": {}, "file": "stand-in",
            "ways": {9: [[1.0, 0.0, 0.0], [2.0, 0.0, 0.0], [2.9, 0.0, 0.0]]}}

    def go(limit, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=LiftWorld, ways=dict(ways, **more))
        return w, a.level
    w, lv = go(120.0, uses={9: [[4.0, 0.0, 0.5]]})
    used = lv.hop.get("uses") or lv.summary()["hops"][0]["uses"]
    assert [q[0] for q in w.passed] == [9] and used["presses"] <= 2 and w.began is not None, (w.passed, used, w.eye)
    w2, _ = go(120.0)
    assert not w2.passed and w2.began is None, (w2.passed, w2.began)
    # the first of two does nothing: the second after USE_TRIES presses
    w3, lv3 = go(200.0, uses={9: [[2.9, 1.0, 0.5], [4.0, 0.0, 0.5]]})
    used3 = lv3.summary()["hops"][0]["uses"]
    assert [q[0] for q in w3.passed] == [9] and switches.USE_TRIES < used3["presses"] <= switches.USE_TRIES + 2, (w3.passed, used3)
    # one out of reach is nobody's
    w4, lv4 = go(90.0, uses={9: [[8.0, 0.0, 0.5]]})
    assert not w4.passed and "uses" not in lv4.summary()["hops"][0], w4.passed
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nstart 0 0 1 0\nuse 9 1 2 3\nuse 9 4 5 6\n")
        assert way_files.read_ways(path)["uses"] == {9: [[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]]}
    return "the lift set going at %.0f s with %d press, the wait passed at %.0f s; without the line not in 120 s; the second of " \
        "two switches after %d presses" % (w.began, used["presses"], w.passed[0][1], used3["presses"])


@check
def level_switch_on_way():
    """A way file's "press" line: a switch beside the way opens what lies across it. The unit stops at the way's place
    nearest to the switch, uses it until something near it has moved, once, and walks on; without the line the way stays
    shut. The line belongs to a way that leads into the one walked, too. A switch that moves nothing is used USE_TRIES
    times, and the report has that number."""
    class SwitchWorld(LevelWorld):
        """LevelWorld with a wall at x 5 that the control at 2.0 1.1 takes away: held for 6 reads, its arm swings."""
        def __init__(self, *a, **k):
            LevelWorld.__init__(self, *a, **k)
            self.centre, self.radius, self.front = [2.0, 1.1, 1.5], 0.3, -90.0
            self.over, self.used = 0, None

        def settle(self):
            self.over = self.over + 1 if self.pressed is not None and self.target_taken() else 0
            if self.used is None and self.over >= 6:
                self.used = self.t
            if (self.used is None or self.t < self.used + 3.0) and self.eye[0] > 5.0:
                self.eye[0] = 5.0

    class SwitchWatcher(UnitWatcher):
        """UnitWatcher with a machine (60) beside the switch and one far off (61) that moves all the while."""
        def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
            return [(60, common.OBJECT_MACHINE, 0x3d0000), (61, common.OBJECT_MACHINE, 0x3e0000)] if common.OBJECT_MACHINE in types else []

        def read_at(self, address, size):
            w, at = self.world, common.MACHINE_AT
            if address not in (0x3d0000, 0x3e0000):
                return UnitWatcher.read_at(self, address, size) if address < 0x3d0000 else None
            raw = bytearray(size)
            struct.pack_into("<3f", raw, at["centre"], *((3.0, 1.5, 1.0) if address == 0x3d0000 else (40.0, 0.0, 1.0)))
            struct.pack_into("<f", raw, at["open"], w.t if address == 0x3e0000 else 0.0 if w.used is None else
                             min(1.0, (w.t - w.used) / 3.0))
            return bytes(raw)
    SwitchWorld.watcher_class = SwitchWatcher
    SwitchWorld.body = SwitchWorld.shield = 1.0
    SwitchWorld.foe, SwitchWorld.foe_until = [90.0, 90.0, 1.0], -1.0
    boxes = {9: ((8.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "holds": {}, "avoid": {}, "file": "stand-in",
            "ways": {9: [[1.0, 0.0, 0.0], [2.0, 0.2, 0.0], [3.5, 0.0, 0.0], [6.0, 0.0, 0.0], [8.0, 0.0, 0.0]]}}

    class DeadSwitchWorld(SwitchWorld):
        """SwitchWorld with a switch that does nothing."""
        def settle(self):
            SwitchWorld.settle(self)
            self.used = None

    def go(limit, kind=SwitchWorld, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=kind, cell=0, fine=0, ways=dict(ways, **more))
        return w, a.level
    w, lv = go(120.0, presses={9: [[2.0, 1.1, 0.5]]})
    s = lv.summary()["switches"]
    assert [q[0] for q in w.passed] == [9] and w.used and len(s) == 1 and 1 <= s[0]["presses"] <= 3 and s[0]["moved"] == [60], (
        w.passed, w.used, s, [q["what"] for q in lv.rows][-12:])
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "The switch beside the way to volume 9, at 2.0 1.1 0.5" in text and "it moved object 60" in text, text
    w2, lv2 = go(120.0)
    assert not w2.passed and w2.used is None and not lv2.summary()["switches"], (w2.passed, w2.used)
    # the way in two pieces, the switch beside the first of them
    line = ways["ways"][9]
    w3, lv3 = go(120.0, ways={7: line[:3], 9: line[2:]}, presses={7: [[2.0, 1.1, 0.5]]})
    assert [q[0] for q in w3.passed] == [9] and [n["moved"] for n in lv3.summary()["switches"]] == [[60]], (
        w3.passed, lv3.summary()["switches"])
    w4, lv4 = go(120.0, kind=DeadSwitchWorld, presses={9: [[2.0, 1.1, 0.5]]})
    s4, told = lv4.summary()["switches"], "\n".join(q["what"] for q in lv4.rows)
    assert not w4.passed and [(n["presses"], n["moved"]) for n in s4] == [(switches.USE_TRIES, [])], (w4.passed, s4)
    assert "used %d times: nothing near it has moved" % switches.USE_TRIES in told, told[-1500:]
    return "used at %.0f s with %d press%s, passed at %.0f s; without the line not in 120 s" % (
        w.used, s[0]["presses"], "" if s[0]["presses"] == 1 else "es", w.passed[0][1])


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
        if on and not self.was_struck and self.held_weapons[self.slot][0] == 12:
            for thing, mark in ((380, 91), (379, 92)):
                if geometry.flat(self.unit(), self.struck_at[mark]) <= 1.3 and \
                        abs(geometry.off(self.yaw, geometry.bearing(self.eye, self.struck_at[mark]))) <= 30.0:
                    self.first_blow = self.first_blow or self.t
                    self.hung[thing] = max(0.0, self.hung[thing] - 0.4)
        self.was_struck = on


class CutWatcher(ArmsWatcher):
    """ArmsWatcher that reads the two things and their marks, and weapon 12 as of a kind of its own."""

    def named_object(self, name):
        return {380: 0x10000 * 41, 379: 0x10000 * 42, 91: 0x10000 * 43, 92: 0x10000 * 44}.get(name)

    def value(self, spec):
        return self.world.flags[31] if spec[0] == scripts_read.script_global_spec(31) else ArmsWatcher.value(self, spec)

    def read_at(self, address, size):
        w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
        if idx in (40, 41) and at == common.OBJECT_VITALITY:
            return struct.pack("<4f", 1.0, 0.0, w.hung[380 if idx == 40 else 379], 0.0)
        if idx in (42, 43) and at == memory.UNIT_CENTRE:
            return struct.pack("<3f", *w.struck_at[91 if idx == 42 else 92])
        if at == 0 and 10 <= idx <= 12:
            return struct.pack("<i", 0x7000 + (4 if idx == 12 else 1))
        return ArmsWatcher.read_at(self, address, size) if idx < 10 or at == arms.WEAPON_ROUNDS or idx == 12 else None

    def record(self, group, handle):
        return None


CUT_LINES = {"cuts": {9: {"tests": [(31, "is", 1)], "things": [(380, 91), (379, 92)]}}, "blades": {9: [[1.0, 2.5, 0.0]]}}


def cut_run(lines, kind=CutWorld, limit=260.0, **kw):
    """A CutWorld with a blade that lies about, by a way file of these LINES: the world, the level answer."""
    ways = dict({"ways": {}, "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}, **lines)
    return fire_world_run(watcher=CutWatcher, kind=kind, foe_until=-1.0, foe=(30.0, 30.0, 1.0), fight=True, limit=limit,
                          rounds=((0, 0), (30, 0)), lying=[[1.0, 2.5, 1.0], [30, 90]], ways=ways, **kw)


@check
def level_cut():
    """A way file's "cut" and "blade" lines: two things hang there that only a blade takes anything from. The unit takes the
    blade that lies at the line's place in place of its empty weapon, goes to each and strikes until it is gone, and only
    then to the waits; not before a script global tells that it is time, and not at all without the lines."""
    w, lv = cut_run(CUT_LINES)
    s = lv.summary()["struck down"]
    assert [n["object"] for n in s] == [380, 379] and all(n["gone"] and n["strokes"] >= 3 for n in s) and w.first_blow > 40.0 and \
        [q[0] for q in w.passed] == [9, 12], (s, w.hung, w.first_blow, w.passed, [q["what"] for q in lv.rows][-14:])
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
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
        not any(w.hung.values()), (w.backs, lv.backs, w.hung, [q["what"] for q in lv.rows][-12:])


@check
def cut_lines():
    """The "cut" and "blade" lines read, and a cut without a blade refused. A gun dropped beside one of three places is no
    blade; of one place's line, what lies there is."""
    with scratch_folder() as folder:
        path = os.path.join(folder, "way.txt")

        def lines(text):
            with open(path, "w") as f:
                f.write(text)
            return way_files.read_ways(path)
        got = lines("level 7\ncut 9 global 31 is 1 380/91 379/92\nblade 9 1.0 2.5 0.0\n")
        assert {k: got[k] for k in CUT_LINES} == CUT_LINES, got
        for bad in ("cut 9 380/91\n", "cut 9 380\nblade 9 1 2 0\n", "cut 9 global 31 380/91\nblade 9 1 2 0\n"):
            try:
                lines(bad)
            except ValueError:
                continue
            raise AssertionError("taken: %r" % bad)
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
            self.car = [max(1.0, c + x * ahead * self.SPEED_AIR * self.FRAME) if k == 2 else c + x * ahead * self.SPEED_AIR * self.FRAME
                        for k, (c, x) in enumerate(zip(self.car, d))]
            self.eye = [self.car[0], self.car[1], self.car[2] + 0.6]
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
    THINGS = {41: [2.5, 3.0, 1.0], 42: [3.0, 2.2, 1.0], 43: [3.0, 3.8, 1.0]}

    def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
        return (RuleWatcher.objects(self, types, most) if 0 in types else []) + (
            [(k, 1, 0x10000 * (k + 1)) for k in (40, 41, 42, 43)] if 1 in types else [])

    def object_type(self, handle):
        return 1 if 40 <= handle & 0xffff <= 43 else 0

    def read_at(self, address, size):
        w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
        if idx == 1 and at == common.OBJECT_PARENT:
            return struct.pack("<i", 0x00010028 if w.inside_car else -1)
        if at == riding.UNIT_SEAT:
            return struct.pack("<h", 0)
        if idx == 50:
            return struct.pack("<i", -1)            # (the driver of 41 has no sibling)
        if idx not in (40, 41, 42, 43):
            return RuleWatcher.read_at(self, address, size)
        raw = bytearray(0x138)
        struct.pack_into("<2i", raw, 0x10, 0x00010032 if idx == 41 else -1, -1)
        struct.pack_into("<3f", raw, memory.UNIT_CENTRE, *(w.car if idx == 40 else self.THINGS[idx]))
        struct.pack_into("<3f", raw, riding.VEHICLE_FACING, 1.0, 0.0, 0.0)
        struct.pack_into("<3f", raw, riding.VEHICLE_UP, 0.0, 0.0, -1.0 if idx == 43 else 1.0)
        if idx == 42:
            raw[riding.VEHICLE_WRECK[0]] |= riding.VEHICLE_WRECK[1]
        return bytes(raw[at:at + size])


FLY_BOXES = {9: ((40.0, 0.0, 12.0), 0.0, (16.0, 6.0, 6.0), 0xffff), 12: ((60.0, 4.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}
FLY_LINES = "level 30\nstart 0 0 1 0\nway 9 1 0 0 2 1 0\nonce 9 12\nboard 9 4 3 0\n" \
            "fly 9 6 3 4 20 0 11 40 0 11 52 0 10 60 0 0.5\nway 12 60 0 0 60 2 0 60 4 0\n"


def ways_of(text):
    """A way file of these lines, read."""
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write(text)
        return way_files.read_ways(path)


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
    ways = ways_of(FLY_LINES + "or 9 1 1 0 0 3 0 0\npress 9 1 1 0\n")
    assert ways["once"] == {9, 12} and ways["ors"] == {9: [[[1.0, 0.0, 0.0], [3.0, 0.0, 0.0]]]} and \
        ways["presses"] == {9: [[1.0, 1.0, 0.0]]} and ways["boards"][9] == [[4.0, 3.0, 0.0]] and len(ways["flies"][9]) == 5, ways
    for bad in ("fly 9 1 2 3\n", "or 9 1 1 2 3\n"):
        try:
            ways_of(bad)
        except ValueError:
            continue
        raise AssertionError("taken: %r" % bad)
    return "5 kinds of line"


@check
def level_flight_flown():
    """Checks that the unit follows a way file's "board" and "fly" lines over a cliff to a volume in the air.
    It stays aboard until the wait passes, then gets out and goes on foot. It leaves occupied vehicles, wrecks
    and overturned vehicles alone."""
    w, lv = fly(FlyWorld, ways_of(FLY_LINES), FLY_BOXES)
    told = [q["what"] for q in lv.rows]
    s = lv.summary()
    assert w.taken and [q[0] for q in w.passed] == [9, 12] and w.left_car > w.passed[0][1], (
        w.taken, w.passed, w.left_car, w.eye, s["flights"], told[-15:])
    assert [n["volume"] for n in s["flights"]] == [9] and s["flights"][0]["to"] and s["flights"][0]["seat"] == 0, s["flights"]
    assert any("object 40 at" in q for q in told) and not any("object 4%d at" % k in q for k in (1, 2, 3) for q in told), told
    assert "In a vehicle's seat 0 from" in "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    return "in the seat at %.0f s, the first wait passed in the air at %.0f s, out at %.0f s, the next on foot at %.0f s" % (
        w.taken, w.passed[0][1], w.left_car, w.passed[1][1])


@check
def level_flight_none():
    """The same without those two lines: the unit does not get there."""
    w, _ = fly(FlyWorld, dict(ways_of(FLY_LINES), flies={}, boards={}), FLY_BOXES, 100.0)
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
    """The lines for that world: the goal before the flight leads on to it."""
    ways = ways_of(FLY_LINES)
    return dict(ways, goals=[[9], [12]], once={9}, onwards={9: (12, 0.0)}, boards={12: ways["boards"][9]}, flies={12: ways["flies"][9]},
                ways={9: [[1.0, 0.0, 0.0], [2.0, 1.0, 0.0]], 12: [[2.0, 1.0, 0.0], [2.6, 1.0, 0.0]]})


LATER_BOXES = {9: ((2.0, 1.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: FLY_BOXES[9]}


@check
def level_flight_unasked():
    """Without the "onward" line that flight is not begun."""
    z, _ = fly(LaterWorld, dict(later_ways(), onwards={}), LATER_BOXES, 100.0)
    assert [q[0] for q in z.passed] == [9] and z.taken is None, (z.taken, z.passed)


@check
def level_flight_onward():
    """A volume in the air that the scripts wait for only once the player sits in a vehicle: an "onward" line leads to it. And
    what such a level's goals ask of the unit: which waits it still goes for, and when it stays by the vehicles."""
    ways = ways_of(FLY_LINES)
    y, ly = fly(LaterWorld, later_ways(), LATER_BOXES)
    assert [q[0] for q in y.passed] == [9, 12] and y.passed[0][1] < y.taken < y.passed[1][1] < y.left_car, (
        y.taken, y.passed, y.left_car, y.eye, ly.summary()["flights"], [q["what"] for q in ly.rows][-15:])
    # and a volume of a "once" line is not gone for again, whichever script asks
    assert (77, 9) not in ly.goal_waits([(77, 9), (77, 12)]) and (77, 12) in ly.goal_waits([(77, 9), (77, 12)]), ly.passed
    # (nor one before a goal that has passed, in a run that began after it)
    ly.passed, before = [(77, 12)], ly.passed
    assert (77, 9) not in ly.goal_waits([(77, 9), (77, 12)]), (ly.goals(), ly.passed)
    ly.passed = []
    assert ly.goal_waits([(77, 9), (77, 12)]) == [(77, 9), (77, 12)], (ly.goals(), ly.passed)
    ly.passed = before
    # (beside an edge the unit steps back only to where it, or the way, has been)
    ways, track, ly.track = ly.ways, ly.track, [{"at": [float(k), 0.0, 1.0]} for k in range(5)]
    ly.passed, ly.target, ly.kept, spot = [], (77, 9), None, [4.0, 0.0, 1.0]
    got = [ly.footing(spot, 90.0, 1.0)]
    ly.ways = dict(ways, edges={9}, ways={9: [[4.0, 0.0, 0.0], [4.0, -3.0, 0.0]]})
    got += [ly.footing(spot, d, 1.0) for d in (90.0, 180.0, 0.0, -90.0)]
    ly.target = (77, 12)
    got.append(ly.footing(spot, 90.0, 1.0))
    assert ly.frame is not None and got == [True, False, True, False, True, True], (got, ly.frame)
    ly.ways["avoid"] = {9: [(5.0, 2.0, 1.0)], 12: [(8.0, 2.0, 1.0)]}
    assert ly.edge_holes() == [], ly.edge_holes()
    ly.target = (77, 9)
    assert len(ly.edge_holes()) == 1 and ly.edge_holes()[0][2] == 1.0, ly.edge_holes()
    ly.ways, ly.track, ly.target = ways, track, None
    # (nor one of an "over" line, once the level's script globals tell that the story is past it)
    ly.passed, value = [], ly.watch_value
    for told, left in ((1, [(77, 12)]), (0, [(77, 9), (77, 12)]), (None, [(77, 9), (77, 12)])):
        ly.watch_value = lambda spec: told
        ly.ways = dict(ly.ways, overs={9: {"tests": [(23, "is", 1)], "most": 900.0}})
        assert ly.goal_waits([(77, 9), (77, 12)]) == left, (told, left)
    ly.passed, ly.watch_value = before, value
    del ly.ways["overs"]
    # (while the wait for a flight is too early the unit stays by the vehicles, whoever a script wants dead)
    early, flown, ly.early, ly.flown = ly.early, ly.flown, {}, set()
    got = [ly.flight_waited()]
    for ly.early, ly.flown in (({(77, 12): {"to": None}}, set()), ({(77, 12): {"to": 5.0}}, set()),
                               ({(77, 12): {"to": None}}, {12}), ({(77, 9): {"to": None}}, set())):
        got.append(ly.flight_waited())
    assert got == [False, True, False, False, False], got
    # (and so with no script asking for it yet: the goal after the last one passed, or after the one in whose box the unit stands)
    ly.early, ly.flown, value, at, box = {}, set(), ly.watch_value, ly.unit_at, ly.read_box(9)
    ly.ways, got = dict(ways, afters={12: {"tests": [(33, "not", 0)], "most": 900.0}}), []
    inside = geometry.volume_centre(*[box["volume " + k] for k in ("position", "forward", "up", "extents")])
    for told, ly.passed, ly.unit_at in ((0, [(77, 9)], inside), (1, [(77, 9)], inside), (0, [(77, 12)], inside), (0, [], inside),
                                        (0, [], [900.0, 900.0, 0.0])):
        ly.watch_value = lambda spec: told if spec == scripts_read.script_global_spec(33) else value(spec)
        got.append(ly.flight_waited())
    ly.early, ly.flown, ly.watch_value, ly.unit_at, ly.ways, ly.passed = early, flown, value, at, ways, before
    assert got == [True, False, False, True, False], (got, ly.goals())


@check
def level_vehicles():
    """Each vehicle near the unit is kept once, as first read: its place, whether anybody sits in it (its children in the
    object list), whether it is a wreck or closed to the player; one further off is not, until the unit is near; and the
    report tells how many could be driven."""
    def raw(child=0xffff, parent=0xffff, wreck=False, closed=False):
        got = bytearray(0x138)
        struct.pack_into("<I", got, 0, 0xe0000030)
        struct.pack_into("<II", got, 0x10, 0xffff0000 | child, 0xffff0000 | parent)
        struct.pack_into("<f", got, 0x84, 1.0)
        got[0x10a], got[0x135] = 4 if wreck else 0, 0x10 if closed else 0
        return bytes(got)
    things = {10: raw(), 11: raw(child=20), 12: raw(wreck=True), 13: raw(closed=True), 14: raw()}

    class Pool:
        def objects(self, types=(0, 1), most=0):
            return [(i, 1, i << 16) for i in things if 1 in types] + ([(21, 0, 21 << 16)] if 0 in types else [])

        def object_address(self, handle):
            return (handle & 0xffff) << 16

        def read_at(self, address, size):
            i, at = address >> 16, address & 0xffff
            if at == 0xc:
                # (a weapon rides first, then the driver, then nothing)
                return struct.pack("<I", {20: 0xffff0015}.get(i, 0xffffffff))
            return things.get(i) if size == 0x138 else None
    w = FightWorld([0.0, 0.0, 1.6], {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, (9,))
    lv = answer_of(w, FightWatcher)
    seen = lambda i, d: {"index": i, "kind": 1, "distance": d, "height": 0.5, "at": [d, 0.0, 1.0], "peace": True}
    lv.others = [seen(i, 5.0 * (i - 9)) for i in (10, 11, 12, 13)] + [seen(14, 60.0), dict(seen(15, 3.0), kind=0)]
    lv.note_vehicles(Pool(), 10.0)
    lv.others = [seen(10, 30.0), seen(14, 20.0)]
    lv.note_vehicles(Pool(), 20.0)
    got = lv.summary()["vehicles"]
    assert [(v["index"], v["run second"], v["away"], v["sit in it"], v["wreck"], v["closed"]) for v in got] == [
        (10, 10.0, 5.0, 0, False, False), (11, 10.0, 10.0, 1, False, False), (12, 10.0, 15.0, 0, True, False),
        (13, 10.0, 20.0, 0, False, True), (14, 20.0, 20.0, 0, False, False)], got
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=[])))
    assert "Vehicles within 40 of the unit: 5, of them 2 that nobody sat in" in text and "1 in it" in text, text
    return "5 vehicles, 2 of them free"
