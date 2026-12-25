"""port/winplay/tests/test_things.py: what is used on the way: switches, loose things, a flight, a ship, vehicles."""

import os
import struct
import tempfile

from winplay import geometry, image, memory, player_report
from winplay.player import arms, common, deck, level, riding, scripts_read, switches, way_files, weapons
from winplay.tests.support import check, put_back, scratch_folder
from winplay.tests.worlds import DeviceWorld
from winplay.tests.level_worlds import BackScripts, LevelWorld, level_world_run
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
    shut. The line belongs to a way that leads into the one walked, too."""
    class SwitchWorld(LevelWorld):
        """LevelWorld with a wall at x 5 that the control at 2.0 0.9 takes away: held for 6 reads, its arm swings."""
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

    def go(limit, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=SwitchWorld, cell=0, fine=0, ways=dict(ways, **more))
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
    return "used at %.0f s with %d press%s, passed at %.0f s; without the line not in 120 s" % (
        w.used, s[0]["presses"], "" if s[0]["presses"] == 1 else "es", w.passed[0][1])


@check
def level_cut():
    """A way file's "cut" and "blade" lines: two things hang there that only a blade takes anything from. The unit takes the
    blade that lies at the line's place in place of its empty weapon, goes to each and strikes until it is gone, and only
    then to the waits; not before a script global tells that it is time, and not at all without the lines."""
    class CutWorld(ArmsWorld):
        """ArmsWorld with the named objects 380 and 379, struck at the marks 91 and 92 by weapon 12 alone."""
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
                return struct.pack("<i", 0x7000 + (4 if idx == 12 else 1))     # (weapon 12 is of a kind of its own)
            return ArmsWatcher.read_at(self, address, size) if idx < 10 or at == arms.WEAPON_ROUNDS or idx == 12 else None

        def record(self, group, handle):
            return None
    rule = {"cuts": {9: {"tests": [(31, "is", 1)], "things": [(380, 91), (379, 92)]}}, "blades": {9: [[1.0, 2.5, 0.0]]}}
    ways = {"ways": {}, "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
    go = lambda **kw: fire_world_run(watcher=CutWatcher, kind=CutWorld, foe_until=-1.0, foe=(30.0, 30.0, 1.0), fight=True,
                                     rounds=((0, 0), (30, 0)), lying=[[1.0, 2.5, 1.0], [30, 90]], limit=260.0, **kw)
    w, lv = go(ways=dict(ways, **rule))
    w2, lv2 = go(ways=dict(ways))
    s = lv.summary()["struck down"]
    assert [n["object"] for n in s] == [380, 379] and all(n["gone"] and n["strokes"] >= 3 for n in s) and w.first_blow > 40.0 and \
        [q[0] for q in w.passed] == [9, 12], (s, w.hung, w.first_blow, w.passed, [q["what"] for q in lv.rows][-14:])
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "Object 380, struck at with a blade" in text and "down at" in text, text
    assert w2.hung == {380: 1.0, 379: 1.0} and not lv2.summary()["struck down"], (w2.hung, lv2.summary()["struck down"])
    # with no script waiting for anything a set back is seen all the same, and the way walked before it is not gone on with
    class NoWaitWorld(CutWorld):
        def __init__(self, start, boxes, waits, **k):
            CutWorld.__init__(self, start, boxes, (), **k)
    w3, lv3 = fire_world_run(watcher=CutWatcher, kind=NoWaitWorld, foe_until=-1.0, foe=(30.0, 30.0, 1.0), fight=True, back_at=48.0,
                             rounds=((0, 0), (30, 0)), lying=[[1.0, 2.5, 1.0], [30, 90]], limit=200.0, ways=dict(ways, **rule))
    assert w3.backs == 1 and len(lv3.backs) == 1 and abs(lv3.backs[0]["run second"] - 48.0) < 3.0 and not lv3.passed and \
        not any(w3.hung.values()), (w3.backs, lv3.backs, w3.hung, [q["what"] for q in lv3.rows][-12:])
    # a gun dropped beside one of three places is no blade; of one place's line, what lies there is
    three = [[0.0, 0.0, 0.0], [9.0, 0.0, 0.0], [0.0, 9.0, 0.0]]
    lie = [("blade", 1, [0.1, 0.0, 0.0]), ("blade", 2, [9.0, 0.2, 0.0]), ("gun", 3, [0.0, 8.5, 0.0]), ("gun", 4, [4.0, 4.0, 0.0])]
    assert weapons.blade_kinds(lie, three) == {"blade"} and weapons.blade_kinds(lie, three[2:]) == {"gun"} and \
        weapons.blade_kinds(lie, []) == set() and weapons.blade_kinds([], three) == set()
    # the lines read, and one without the other refused
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "way.txt")
        with open(path, "w") as f:
            f.write("level 7\ncut 9 global 31 is 1 380/91 379/92\nblade 9 1.0 2.5 0.0\n")
        assert (lambda got: (got["cuts"], got["blades"]))(way_files.read_ways(path)) == (rule["cuts"], rule["blades"])
        for bad in ("cut 9 380/91\n", "cut 9 380\nblade 9 1 2 0\n", "cut 9 global 31 380/91\nblade 9 1 2 0\n"):
            with open(path, "w") as f:
                f.write(bad)
            try:
                way_files.read_ways(path)
            except ValueError:
                continue
            raise AssertionError("taken: %r" % bad)
    return "both down at %.0f s with %d strokes; without the lines never" % (s[-1]["gone"], sum(n["strokes"] for n in s))


@check
def level_flight():
    """A way file's "board" and "fly" lines: a volume in the air. The unit walks round a vehicle to its side, takes the seat,
    flies along the places over a wall it cannot pass on foot, stays in the air until the wait has passed, and gets out over
    the flight's end; one that somebody drives, one that is a wreck and one that lies on its back are left alone; without the
    lines it does not get there. And the four new lines as the file has them."""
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
    boxes = {9: ((40.0, 0.0, 12.0), 0.0, (16.0, 6.0, 6.0), 0xffff), 12: ((60.0, 4.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nstart 0 0 1 0\nway 9 1 0 0 2 1 0\nor 9 1 1 0 0 3 0 0\npress 9 1 1 0\nonce 9 12\n"
                    "board 9 4 3 0\nfly 9 6 3 4 20 0 11 40 0 11 52 0 10 60 0 0.5\nway 12 60 0 0 60 2 0 60 4 0\n")
        ways = way_files.read_ways(path)
        assert ways["once"] == {9, 12} and ways["ors"] == {9: [[[1.0, 0.0, 0.0], [3.0, 0.0, 0.0]]]} and ways["presses"] == {9: [[1.0, 1.0, 0.0]]} and \
            ways["boards"][9] == [[4.0, 3.0, 0.0]] and len(ways["flies"][9]) == 5, ways
        for bad in ("fly 9 1 2 3\n", "or 9 1 1 2 3\n"):
            with open(path, "w") as f:
                f.write(bad)
            try:
                way_files.read_ways(path)
            except ValueError:
                continue
            raise AssertionError("taken: %r" % bad)
    del ways["ors"], ways["presses"]
    got = []
    with put_back(DeviceWorld):
        DeviceWorld.FRAME = 0.05
        for w in (ways, dict(ways, flies={}, boards={})):
            got.append(fire_world_run(watcher=FlyWatcher, kind=FlyWorld, ways=w, boxes=boxes, fight=True, limit=150.0, read_every=0.1))
    (w, lv), (x, _) = got
    told = [q["what"] for q in lv.rows]
    s = lv.summary()
    assert w.taken and [q[0] for q in w.passed] == [9, 12] and w.left_car > w.passed[0][1], (
        w.taken, w.passed, w.left_car, w.eye, s["flights"], told[-15:])
    assert [n["volume"] for n in s["flights"]] == [9] and s["flights"][0]["to"] and s["flights"][0]["seat"] == 0, s["flights"]
    assert any("object 40 at" in q for q in told) and not any("object 4%d at" % k in q for k in (1, 2, 3) for q in told), told
    assert "In a vehicle's seat 0 from" in "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert x.taken is None and not x.passed, (x.taken, x.passed)

    # A volume in the air that the scripts wait for only once the player sits in a vehicle: an "onward" line leads to it
    class LaterWorld(FlyWorld):
        def threads(self):
            keep = self.waits
            if keep and keep[0] == 12 and self.taken is None:
                self.waits = []
            got = FlyWorld.threads(self)
            self.waits = keep
            return got
    later = dict(ways, goals=[[9], [12]], once={9}, onwards={9: (12, 0.0)}, boards={12: ways["boards"][9]}, flies={12: ways["flies"][9]},
                 ways={9: [[1.0, 0.0, 0.0], [2.0, 1.0, 0.0]], 12: [[2.0, 1.0, 0.0], [2.6, 1.0, 0.0]]})
    got, over = [], {9: ((2.0, 1.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: boxes[9]}
    with put_back(DeviceWorld):
        DeviceWorld.FRAME = 0.05
        for q in (later, dict(later, onwards={})):
            got.append(fire_world_run(watcher=FlyWatcher, kind=LaterWorld, ways=q, boxes=over, fight=True, limit=150.0, read_every=0.1))
    (y, ly), (z, lz) = got
    assert [q[0] for q in y.passed] == [9, 12] and y.passed[0][1] < y.taken < y.passed[1][1] < y.left_car, (
        y.taken, y.passed, y.left_car, y.eye, ly.summary()["flights"], [q["what"] for q in ly.rows][-15:])
    assert [q[0] for q in z.passed] == [9] and z.taken is None, (z.taken, z.passed)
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
        ly.watch_value = lambda spec: told
        got.append(ly.flight_waited())
    ly.early, ly.flown, ly.watch_value, ly.unit_at, ly.ways, ly.passed = early, flown, value, at, ways, before
    assert got == [True, False, False, True, False], (got, ly.goals())
    return "in the seat at %.0f s, the first wait passed in the air at %.0f s, out at %.0f s, the next on foot at %.0f s" % (
        w.taken, w.passed[0][1], w.left_car, w.passed[1][1])


@check
def level_on_board():
    """The fight on board of an object, by a way file's deck lines. The unit that comes on board goes to the post and not
    down into the volume below; one of the crew that no line reaches is not fired at; after a while a shot down the slope
    brings it up to where the unit sees it, and it is gone; then the unit goes down until the volume's wait has passed, comes
    up again, and with nobody left the walk goes on. Hurt on the upper floor it goes to the roof until it is whole. Without
    the lines it goes straight down to the one below. Nothing of the retreat, the step back or a grenade close by while on
    board; a weapon that bursts is changed for the other."""
    names, tags, scenario, volumes, model, nodes, thing, definition = (0x900000 + 0x10000 * k for k in range(8))
    # the object's frame: its front toward the start, its middle 10 from it, its upper floor at the world's
    matrix = (1.0, 0.0, -1.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 10.0, -2.31)

    class DeckWatcher(FightWatcher):
        base = image.IMAGE_BASE

        def __init__(self, world):
            FightWatcher.__init__(self, world)
            self.addresses = {"g_object_indices_by_name": 0x800000, "g_tag_instances": 0x800004, "g_scenario": 0x800008}

        def object_address(self, handle):
            return thing if handle & 0xffff == 7 else FightWatcher.object_address(self, handle)

        def read_at(self, address, size):
            if address < 0x800000:
                return FightWatcher.read_at(self, address, size)
            known = {0x800000: ("<I", names), 0x800004: ("<I", tags), 0x800008: ("<I", scenario),
                     scenario + 0x10c: ("<I", volumes), volumes + 0x44 * 9 + 8: ("<i", 0x1234), names + 4 * 102: ("<i", 0x120007),
                     thing: ("<I", 0xe1230005), thing + 0x116: ("<h", 0x200), tags + 16 * 5 + 8: ("<I", definition),
                     definition + 0x38: ("<i", 0x770006), tags + 16 * 6 + 8: ("<I", model), model + 0x78: ("<i", 1),
                     model + 0x7c: ("<I", nodes), nodes: ("<i", 0x1234), thing + 0x200: ("<13f",) + matrix}
            raw = struct.pack(*known[address]) if address in known else None
            return raw if raw is not None and len(raw) == size else None

    class DeckWorld(FightWorld):
        """The one of the crew stands on the lower floor beside the slope's foot; a trigger pulled near the slope's head
        brings it up, 3 s later, to stand in the slope's head."""
        called, most_down = None, 9.0
        hurt, below = None, None

        def frame(self, point=None):
            return geometry.to_node(matrix, point or self.unit())

        def play(self, now, steps):
            x, y, z = self.frame()
            if self.called is None and -1.2 <= x <= 0.6 and z > 3.0 and any(
                    s[1] == "press" and s[2][0].endswith("trigger") for s in steps):
                self.called = self.t
            return FightWorld.play(self, now, steps)

        def read(self):
            FightWorld.read(self)
            x, y, _ = self.frame()
            if self.t > self.scene_end and -6.0 <= x <= 7.0:
                floor = 3.31 if abs(y) > 0.7 or x > -0.6 else max(1.55, 3.31 - (-0.6 - x) * 0.52)
                self.eye[2] = geometry.from_node(matrix, [x, y, floor])[2] + 0.6
                self.most_down = min(self.most_down, x)
            up = self.called is not None and self.t - self.called >= 3.0
            self.foe = geometry.from_node(matrix, [0.0, 0.0, 3.31] if up else [-5.2, 1.6, 1.55])
            if self.hurt is not None and 3.6 <= self.frame()[0] <= 4.4 and self.t >= self.hurt:
                self.shield, self.hurt, self.quiet = 0.2, None, 0.0
            if self.below == "slope" and self.t > self.scene_end and x <= -1.6:
                self.shield, self.below, self.quiet = 0.2, self.t, 0.0

        def inside_box(self, k):
            if k != 9:
                return FightWorld.inside_box(self, k)
            x, y, z = self.frame()
            return -4.91 <= x <= -2.93 and abs(y) <= 1.7 and 1.18 <= z <= 3.02

    class Eyes:
        problem, sights = None, True

        def __init__(self):
            self.answers, self.named = {}, 0

        def ask(self, request):
            n = len(self.answers) + 1
            if "eye" in request:
                self.named += 1 if request.get("on") == [thing, tags] else 0
                high = lambda q: geometry.to_node(matrix, q)[2] > 3.0
                self.answers[n] = {"id": n, "sees": [high(request["eye"]) == high(q) for q in request["at"]]}
            else:
                self.answers[n] = {"id": n, "way": None, "whole": False, "why": "no way", "seconds": 0.1}
            return n

        def answer(self, number):
            return self.answers.get(number)

        take = answer
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "way.txt")
        text = "level 30\ngoals 9 12\ndeck 9  -6 -2.9 0.95  7 2.9 5.65\ndeck 9 post  0.8 1.6 3.31  3.4 1.5 3.31\n" \
            "deck 9 post 3.7 0.6 3.31  4 0 3.31\ndeck 9 down  4 0 3.31  2 0 3.31  -0.6 0 3.31  -2.6 0 2.39  -3.3 0 1.9  -4 0 1.55\n" \
            "deck 9 call  4 0 3.31  2 0 3.31  -0.5 0 3.31\ndeck 9 foot  -4.3 0 1.3\ndeck 9 face  -1.2 0 3.55\n"
        roof = "deck 9 roof  3.4 1.5 3.31  0.8 1.6 3.31  -0.5 1.6 3.31\n"
        read = {}
        for name, lines in (("deck", text), ("roof", text + roof)):
            with open(path, "w") as f:
                f.write(lines)
            read[name] = dict(way_files.read_ways(path), path=None)
        for bad in ("deck 9 aft 1 2 3\n", "deck 9 post 1 2 3\n", "deck 9 1 2 3 4 5\n"):
            with open(path, "w") as f:
                f.write("level 30\n" + bad)
            try:
                way_files.read_ways(path)
            except ValueError:
                continue
            raise AssertionError("taken: " + bad)
    boxes = {9: ((0.0, 0.0, 0.0), 0.0, (1.98, 3.41, 1.84), 102), 12: ((-6.0, -6.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}

    def go(ways, **world):
        begin, eyes = level.LevelAnswer.__init__, Eyes()

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.planner = eyes

        class World(DeckWorld):
            hurt, below = world.pop("hurt", None), world.pop("below", None)

            def __init__(self, *a, **k):
                DeckWorld.__init__(self, *a, **k)
                self.boxes[9] = ([-4.91, -1.74, 1.18], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [1.98, 3.41, 1.84], 102)
        with put_back():
            level.LevelAnswer.__init__ = noted
            return fire_world_run(watcher=DeckWatcher, kind=World, foe_until=1e9, fight=True, foe=(0.0, 3.0, 1.0),
                                  boxes=boxes, ways=ways, shield=0.02, foe_shield=0.2, **world) + (eyes,)
    w, lv, eyes = go(read["deck"], limit=480.0)
    rows, d = [r["what"] for r in lv.rows], lv.summary()["on board"]
    assert [p[0] for p in w.passed] == [9, 12] and w.foe_gone is not None and w.called is not None and eyes.named > 20, (
        w.passed, w.foe_gone, w.called, d, rows[-25:])
    order = [next((k for k, q in enumerate(rows) if t in q), -1) for t in (
        "on board of object 7", "the call down the slope", "a fight begins", "down to volume 9", "the walk's turn")]
    assert -1 not in order and order == sorted(order) and d[0]["posts"] >= 3 and d[0]["calls"] == d[0]["throws"] == 1 and \
        d[0]["downs"] == 1 and w.deaths == 0 and -3.9 < w.most_down < -2.93, (order, d, w.most_down, rows)
    first = [r["run second"] for r in lv.rows if "a burst" in r["what"] or "the view kept on" in r["what"]]
    assert first and min(first) > w.called and not lv.retreats, (first[:3], w.called)
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "On board of an object" in text, text
    # without the lines: down among them at once
    w2, lv2, _ = go(dict(read["deck"], decks={}), limit=120.0)
    assert w2.called is None and w2.most_down < -2.0 and not lv2.summary()["on board"], (w2.called, w2.most_down)
    w3, lv3, _ = go(read["roof"], limit=220.0, hurt=55.0)
    d3 = lv3.summary()["on board"]
    assert w3.hurt is None and d3[0]["roofs"] == 1 and d3[0]["posts"] >= 2 and w3.deaths == 0, (w3.hurt, d3)
    # hurt on the slope: up again to the post, and down once more when it is whole
    w4, lv4, _ = go(read["deck"], limit=480.0, below="slope")
    d4 = lv4.summary()["on board"]
    assert isinstance(w4.below, float) and d4[0]["ups"] == 1 and [q[0] for q in w4.passed] == [9, 12] and w4.deaths == 0, (
        w4.below, d4, w4.passed, [r["what"] for r in lv4.rows][-25:])
    # the rules one by one
    lv.planner, lv.deck, lv.sight, lv.last_second = eyes, {"released": False}, {}, 10.0
    assert not lv.in_sight({"index": 5, "distance": 3.0, "height": 0.0}) and lv.in_sight({"index": 5, "distance": 1.0, "height": 0.0})
    lv.deck = None
    assert lv.in_sight({"index": 5, "distance": 3.0, "height": 0.0})
    lv.with_rounds, lv.most_loaded = {1, 2}, {1: 8, 2: 36}
    assert lv.bursting({"index": 1}) and not lv.bursting({"index": 2}) and not lv.bursting({"index": 3})
    lv.grenades, lv.threw_at, foe = 2, None, {"index": 5, "distance": 3.5, "shield": 1.0, "at": [0.0, 0.0, 0.0]}
    got = []
    for deck_places in (None, {}):
        lv.deck, lv.others = deck_places, []
        got.append(lv.may_throw(foe, [foe], {}, 10.0, False))
    assert got == [True, False], got
    # a place under an edge 0.3 before the unit: a push long enough to step off it, with no jump however often it was tried;
    # one as near on the unit's own floor: a short one, and a jump after three that gained nothing
    pushed = []
    lv._push = lambda *a, **k: pushed.append((len(a[6]), k["reads"]))
    lv.carrier = {"matrix": (1.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0), "lines": {}}
    for low in (True, False):
        at = [2.8, 0.0, 5.24 if low else 3.31]
        lv.deck = {"walk": {"name": "post", "places": [[3.3, 0.0, 3.31]], "at": 0, "held": 4, "best": 0.5}, "note": {}}
        assert lv.deck_walk(None, None, 0.0, 10.0, {"unit centre": at, "direction": [1.0, 0.0, 0.0]}, "post", at)
    assert pushed[0][0] == 2 and pushed[0][1] >= deck.DECK_DOWN > pushed[1][1] and pushed[1][0] == 3, pushed
    # a weapon that lies there and is gone for comes before the walk back to the post, until it is let be or the unit is hit
    said = []
    lv.carrier = {"matrix": (1.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0), "volume": 9, "by": 7, "lines": {
        "box": [-9.0] * 3 + [9.0] * 3, "post": [[2.0, 0.0, 3.31], [4.0, 0.0, 3.31]]}}
    lv.crew, lv.in_hand, lv.fight_step, lv.load_step = lambda: [], lambda: None, lambda *a: False, lambda *a: False
    lv.arm_step, lv.deck_walk = lambda *a: said.append("weapon") or True, lambda *a: said.append(a[5]) or True

    def aboard(phase):
        """On board for ten seconds, with a fight in the second one."""
        lv.begin_deck(0.0, {"unit centre": [1.0, 0.0, 3.31]}, [1.0, 0.0, 3.31])
        lv.deck.update({"phase": phase, "on at": 9.9, "post at": 5.0, "fought": 2.0})
    for arm, hit in ((None, None), ({"index": 12}, None), ({"index": 12}, 9.5)):
        aboard("post")
        lv.arm, lv.hit_at, lv.last_second = arm, hit, 10.0
        assert lv.deck_step(None, None, 0.0, 10.0, {"unit centre": [1.0, 0.0, 3.31], "direction": [1.0, 0.0, 0.0]}, None)
    assert said == ["post", "weapon", "post"], said
    # just set back, a place on board is one of before it: no push, and none of the rest of its rules
    lv.deck, lv.deck_height, told = None, (8.0, 3.31), len(said)
    for back, on in ((10.0 - 0.5 * deck.DECK_STALE, False), (10.0 - 2.0 * deck.DECK_STALE, True)):
        lv.back_at, lv.deck_height = back, (8.0, 3.31)
        assert lv.deck_step(None, None, 0.0, 10.0, {"unit centre": [1.0, 0.0, 3.31], "direction": [1.0, 0.0, 0.0]}, None) == on and \
            (lv.deck is not None) == on, (back, on, lv.deck)
    assert len(said) == told + 1, said
    # hurt: up to the roof, but behind the wall when that way leads past one of the crew and the wall is near
    lv.carrier["lines"].update(roof=[[2.0, 1.5, 3.31], [-4.0, 1.4, 3.91]], hide=[[3.6, 0.8, 3.31], [2.5, 0.7, 3.31]],
                               down=[[4.0, 0.0, 3.31], [-0.6, 0.0, 3.31], [-4.0, 0.0, 1.55]])
    lv.arm, lv.fight, lv.vital, got = None, None, dict(lv.vital, shield=0.2, **{"max shield": 70.0}), []
    for x, foe in ((4.0, [-1.3, -0.6, 3.4]), (4.0, [-1.3, -0.6, 1.6]), (4.0, [-1.3, -1.8, 3.4]), (0.0, [-1.3, -0.6, 3.4])):
        lv.crew, lv.hit_at = (lambda: [foe]), 9.5
        aboard("watch")
        lv.deck_step(None, None, 0.0, 10.0, {"unit centre": [x, 0.0, 3.31], "direction": [1.0, 0.0, 0.0]}, None)
        got.append((lv.deck["phase"], said[-1], lv.deck["note"]["hides"]))
    assert got == [("hide", "hide", 1), ("roof", "roof", 0), ("roof", "roof", 0), ("roof", "roof", 0)], got
    # a line is joined where the unit can come up to it: not at a place far over it, nor past one with a wall between
    lv.carrier["lines"].update(roof=[[3.4, 1.5, 3.31], [0.8, 1.6, 3.31], [-3.8, 1.4, 3.91], [-3.6, 0.0, 4.07], [-2.4, 0.0, 4.65]])
    lv._push, got = lambda *a, **k: None, []
    for at in ([-1.3, 0.0, 3.3], [-1.7, 1.3, 3.5], [3.5, 1.0, 3.31], [-3.0, 0.1, 4.4]):
        lv.deck.update(walk=None, side=1)
        assert level.LevelAnswer.deck_walk(lv, None, None, 0.0, 10.0, {"unit centre": at, "direction": [1.0, 0.0, 0.0]}, "roof", at)
        got.append(lv.deck["walk"]["at"] + 1)
    assert got == [2, 3, 1, 5], got
    return "at the post, called up after %.0f s, gone at %.0f; down and up again; on to 12 at %.0f s; without the lines " \
        "down at once" % (w.called - d[0]["run second"], w.foe_gone, w.passed[1][1])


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
    lv = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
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
