"""port/winplay/tests/test_doors.py: shut doors: waited at, looked for from the other side, and left."""

import math
import os
import struct

from winplay import geometry, memory, player_report
from winplay.player import common, doors, level
from winplay.tests.support import change, check, put_back, scratch_folder
from winplay.tests.level_worlds import WallWorld, level_world_run
from winplay.tests.fight_worlds import FightWatcher, FightWorld, FireWorld, SquadWorld, UnitWatcher, fire_world_run


class DoorWorld(WallWorld):
    """WallWorld whose wall at x 4 is a door: it opens once the player has been within REACH of its middle for LATE seconds
    in a row, and never without."""
    late, reach = 22.0, 1.2

    def __init__(self, *args, **kw):
        self.beside, self.opened = None, None
        WallWorld.__init__(self, *args, **kw)

    def read(self):
        near = geometry.flat(self.unit(), (4.0, 0.0)) <= self.reach
        self.beside = (self.t if self.beside is None else self.beside) if near else None
        if self.opened is None and self.beside is not None and self.t - self.beside >= self.late:
            self.opened, self.walls = self.t, []
        WallWorld.read(self)


@check
def level_door_wait():
    """A shut door across a way: it opens only for a unit that stays beside it 22 s. The unit stands there with no push that
    counts against the way, none of them a run way's longer one across the door, and walks on once it is open; without the
    rule three failed pushes take it a place back; a door that never opens is waited for DOOR_WAIT seconds, then the way is
    pushed at, stepped back on and left; and once something else opens it the way is walked again."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.2, 0.0, 0.0], [3.5, 0.0, 0.0], [4.1, 0.0, 0.0], [5.2, 0.0, 0.0],
                         [7.0, 0.0, 0.0]]}, "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way",
            "runs": [9]}
    worlds = []

    def read_doors(self, second):
        w = worlds[-1]
        u = w.unit()
        self.doors_near = {} if not rule else {5: {
            "index": 5, "second": second, "centre": [4.0, 0.0, u[2] + 0.3], "away": geometry.flat(u, (4.0, 0.0)),
            "radius": 1.5, "open": 0.0 if w.opened is None else 1.0, "state": "shut" if w.opened is None else "open",
            "flags": 0, "front": True, "others": 0}}
        self.door_states = {k: d["state"] for k, d in self.doors_near.items()}
        return self.doors_near

    def make(late):
        class World(DoorWorld):
            def __init__(self, *args, **kw):
                worlds.append(self)
                DoorWorld.__init__(self, *args, **kw)
        World.late = late
        return World
    def opens(at):
        class World(make(1e9)):
            def read(self):
                if self.opened is None and self.t >= at:
                    self.opened, self.walls = self.t, []
                DoorWorld.read(self)
        return World
    got = {}
    with put_back():
        level.LevelAnswer.read_doors = read_doors
        for name, rule, late in (("waits", True, 22.0), ("never", True, 1e9), ("without", False, 22.0),
                                 ("later", True, None)):
            w, a = level_world_run(limit=140.0 if late else 260.0, boxes=boxes, waits=(9,), kind=make(late) if late else opens(190.0), ways=ways,
                                   walls=(((4.0, -30.0), (4.0, 30.0)),))
            got[name] = (w, a.level.summary()["way file"]["walked"][0], [q["what"] for q in a.level.rows])
            lv = a.level if name == "waits" else lv
        # and a stand for one script ends as the door of another's volume opens
        end = a.level
        for state, over in (("shut", False), ("open", True)):
            end.passed, end.left, end.stand_for, end.stand_doing = [(44, 23)], {(40, 9)}, [44, 300.0], None
            end.shut_out, end.door_states, end.kept = {9: 5}, {5: state}, None
            own = end.stand_by([(0x002c0000, 44, 15, ("call", 15, None, [("call", 259, None, []), ("value", 5, 0)]), 0,
                                 [15, 21, 0])], [(40, 9)], 310.0, None)
            assert (own == [(40, 9)] and end.stand_for is None and not end.left) if over else own is None, (state, own)
    w, n, rows = got["waits"]
    assert w.passed and w.opened and n["backs"] == 0 and n["failed"] <= 2 and n["doors"][0][0] == 5 and \
        20.0 <= n["doors"][0][2] <= doors.DOOR_WAIT and any("a shut door" in q for q in rows), (w.passed, w.opened, n, rows[-8:])
    # no push over several places leads across the door while it is shut
    long = [r["what"] for r in lv.rows if r["run second"] < w.opened and "in one push" in r["what"] and
            int(r["what"].split(" to ")[2].split(" of ")[0]) >= 4]
    assert not long, long
    v, m, rows = got["never"]
    assert not v.passed and v.opened is None and doors.DOOR_WAIT - 2.0 <= m["doors"][0][2] <= doors.DOOR_WAIT and \
        m["backs"] >= 1, (v.passed, m, rows[-8:])
    # a door something else opens later: the way left at it is walked again
    y, _, rows = got["later"]
    assert y.passed and 190.0 < y.passed[0][1] < 240.0 and any("was left at is open: gone for again" in t for t in rows), (
        y.passed, rows[-12:])
    x, q, rows = got["without"]
    assert "doors" not in q and q["failed"] >= 3 and q["backs"] >= 1, (x.passed, w.passed, q)
    return "open %.1f s after the unit came, passed at %.0f s with %d failed pushes; without the rule %s" % (
        n["doors"][0][2], w.passed[0][1], n["failed"],
        "not passed in 140 s" if not x.passed else "at %.0f s with %d, %d step back" % (
            x.passed[0][1], q["failed"], q["backs"]))


@check
def level_stay():
    """A way file's "stay" line: while a door across the way after the named place is shut the unit goes no further than that
    place, pushes at nothing, and walks on once the door opens; without the line it goes up to the shut door; and a door that
    never opens keeps it back for STAY_MOST seconds only. On a way that goes past the place twice, aside to a switch and
    back, it is kept the last time."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    base = {"ways": {9: [[1.0, 0.0, 0.0], [2.0, 0.0, 0.0], [3.2, 0.0, 0.0], [5.0, 0.0, 0.0], [7.0, 0.0, 0.0]]},
            "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
    worlds = []

    def read_doors(self, second):
        w = worlds[-1]
        u = w.unit()
        shut = w.opened is None
        self.door_places[5] = [4.0, 0.0, u[2]]
        self.doors_near = {5: {"index": 5, "second": second, "centre": [4.0, 0.0, u[2]], "away": geometry.flat(u, (4.0, 0.0)),
                               "radius": 1.5, "open": 0.0 if shut else 1.0, "state": "shut" if shut else "open",
                               "flags": 0, "front": True, "others": 0}}
        self.door_states = {5: self.doors_near[5]["state"]}
        return self.doors_near

    def opens(at):
        class World(DoorWorld):
            late = 1e9

            def __init__(self, *args, **kw):
                worlds.append(self)
                self.most, self.times, self.side = 0.0, [], 0.0
                DoorWorld.__init__(self, *args, **kw)

            def read(self):
                if self.opened is None:
                    if self.t >= at:
                        self.opened, self.walls = self.t, []
                    else:
                        self.most, self.side = max(self.most, self.unit()[0]), max(self.side, self.unit()[1])
                DoorWorld.read(self)
        return World
    res = {}
    with put_back():
        level.LevelAnswer.read_doors = read_doors
        for name, at, stays, most in (("stays", 90.0, {9: [1.0, 0.0, 0.0]}, 300.0), ("without", 90.0, {}, 300.0),
                                      ("never", 1e9, {9: [1.0, 0.0, 0.0]}, 30.0), ("twice", 90.0, {9: [1.0, 0.0, 0.0]}, 300.0)):
            change(STAY_MOST=most)
            line = base["ways"][9]
            w, a = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=opens(at), ways=dict(
                                       base, stays=stays, ways={9: line if name != "twice" else [line[0], [1.5, 2.0, 0.0], [0.0, 1.5, 0.0]] + line}),
                                   walls=(((4.0, -30.0), (4.0, 30.0)),))
            res[name] = (w, a.level.summary()["way file"]["walked"], [q["what"] for q in a.level.rows])
    w, n, rows = res["stays"]
    assert w.passed and w.passed[0][1] > 90.0 and w.most < 2.0 and n[0]["failed"] == 0, (w.passed, w.most, n, rows[-8:])
    assert any("the unit stays at place 1 of it" in q for q in rows) and any(
        "on from place 1 of the way: no shut door lies across it" in q for q in rows), rows[-12:]
    x, _, rows = res["without"]
    assert x.most > 2.5 and not any("the unit stays at" in q for q in rows), (x.most, rows[-8:])
    y, _, rows = res["twice"]
    assert y.passed and y.passed[0][1] > 90.0 and y.most < 2.0 and y.side > 1.5 and any(
        "the unit stays at place 4 of it" in q for q in rows), (y.passed, y.most, y.side, rows[-12:])
    v, _, rows = res["never"]
    assert v.most > 2.5 and any("on from place 1 of the way: stood 30 s" in q for q in rows), (v.most, rows[-12:])
    return "kept back %.1f from the door till it opened, passed at %.0f s; without the line %.1f from it" % (
        4.0 - w.most, w.passed[0][1], 4.0 - x.most)


@check
def level_door_hunt():
    """A script that waits, with the player in a volume, for the door behind to shut: an enemy in the door's reach holds it
    open. After DOOR_HUNT_AFTER seconds in the box the enemy is gone for and the wait passes, the unit in the box again; with
    nobody in the door's reach, or the fight off, the unit stands. Who holds the door is told as the game tells it: a unit
    whose sphere meets the door's and that is not marked dead, whatever is left of its body."""
    class ShutWorld(SquadWorld):
        """Volume 9's wait passes once the unit is in its box and the enemy at the door is gone."""
        def read(self):
            keep = list(self.waits)
            SquadWorld.read(self)
            if keep[:1] == [9] and self.waits[:1] != [9] and self.foe_gone is None:
                self.waits = keep
                self.passed = [q for q in self.passed if q[0] != 9]
    by = [1]

    def read_doors(self, second):
        self.doors_near = {5: {"index": 5, "second": second, "centre": [3.0, 9.0, 1.3], "away": 5.0, "radius": 1.5, "open": 1.0,
                               "state": "open", "flags": 1, "front": True, "others": by[0]}}
        self.door_states = {5: "open"}
        return self.doors_near
    def holders(self, door):
        return [{"index": 2, "kind": 0, "body": 1.0, "peace": False, "from door": 1.6}][:by[0]]
    got = {}
    with put_back():
        level.LevelAnswer.read_doors, level.LevelAnswer.door_holders = read_doors, holders
        for name, n, fight in (("held", 1, True), ("nobody", 0, True), ("no fight", 1, False)):
            by[0] = n
            got[name] = fire_world_run(watcher=FightWatcher, kind=ShutWorld, foe_until=1e9, fight=fight, foe=(3.0, 10.5, 1.0),
                                       shield=0.0, limit=200.0 if name == "held" else 120.0)
    (w, lv), rows = got["held"], [r["what"] for r in got["held"][1].rows]
    begun = [r["run second"] for r in lv.rows if "left, 1.60 from the door): gone for" in r["what"]]
    assert w.foe_gone is not None and w.passed and w.passed[0][0] == 9 and len(begun) == 1, (w.foe_gone, w.passed, rows[-14:])
    assert any("in volume 9's box and the wait goes on, a door (object 5) 5.00 away held open by object 2 (kind 0, an enemy" in q
               for q in rows), rows
    for name in ("nobody", "no fight"):
        w2, lv2 = got[name]
        assert w2.foe_gone is None and not w2.passed and not any("gone for" in r["what"] for r in lv2.rows), (name, w2.passed)

    # who holds it: (index, kind, where, its sphere, its body, its team, marked dead)
    units = [(1, 0, 0.5, 0.5, 1.0, 0, 0), (2, 0, 1.9, 0.5, 0.0, 3, 0), (3, 0, 0.6, 0.5, 0.0, 3, 4), (4, 0, 2.1, 0.5, 1.0, 3, 0),
             (6, 1, 2.8, 1.5, 1.0, 1, 0)]

    class Near:
        def objects(self, kinds=(0, 1)):
            return [(i, kind, i * 0x1000) for i, kind, *_ in units]

        def read_at(self, address, size):
            i, kind, at, radius, body, team, dead = next(q for q in units if q[0] == address // 0x1000)
            raw = bytearray(0x200)
            struct.pack_into("<4f", raw, memory.UNIT_CENTRE, at, 0.0, 0.0, radius)
            struct.pack_into("<f", raw, common.OBJECT_VITALITY + 8, body)
            struct.pack_into("<H", raw, doors.UNIT_DEAD, dead)
            struct.pack_into("<h", raw, common.OBJECT_TEAM, team)
            return bytes(raw[address % 0x1000:address % 0x1000 + size])
    lv.watcher, lv.vital = Near(), {"team": 1}
    lv.watch_value = lambda spec: 1 if spec == common.PLAYER_UNIT_HANDLE else 0b10
    who = lv.door_holders({"centre": [0.0, 0.0, 0.0], "radius": 1.5})
    assert [(o["index"], o["body"], o["peace"]) for o in who] == [(2, 0.0, False), (6, 1.0, True)], who
    # one with nothing left of its body is an enemy to the fight only while it is to be struck
    o = {"index": 2, "kind": 0, "peace": False, "body": 0.0, "distance": 2.0, "height": 0.0}
    lv.let_be, lv.finish = {}, set()
    assert not lv.enemy(o)
    lv.finish = {2}
    assert lv.enemy(o)
    return "in the box, after the enemy from %.0f s, it is gone at %.0f s, the wait passes at %.0f s" % (
        begun[0], w.foe_gone, w.passed[0][1])


@check
def level_leave_door():
    """The player's own unit holds a door open whose shutting the script waits for: the walk ends just inside the volume, in
    the door's reach. The unit goes on into the box, to the first place out of reach, the door shuts and the wait passes;
    without the rule it stands there."""
    door = [3.0, 0.4, 1.3]

    class OwnWorld(FireWorld):
        """Volume 9's wait passes once the unit is in its box and out of the door's reach for 2 s."""
        clear = None

        def read(self):
            keep = list(self.waits)
            FireWorld.read(self)
            if math.dist(self.unit(), door) <= 1.9:
                self.clear = None
            elif self.clear is None:
                self.clear = self.t
            if keep[:1] == [9] and self.waits[:1] != [9] and (self.clear is None or self.t - self.clear < 2.0):
                self.waits = keep
                self.passed = [q for q in self.passed if q[0] != 9]

    class OwnWatcher(UnitWatcher):
        def read_at(self, address, size):
            if address & 0xffff == memory.UNIT_CENTRE + 12 and size == 4:
                return struct.pack("<f", 0.4)
            return UnitWatcher.read_at(self, address, size)
    keep = None, doors.DOOR_LEAVES

    def read_doors(self, second):
        self.doors_near = {5: {"index": 5, "second": second, "centre": door, "away": 2.0, "radius": 1.5, "open": 1.0,
                               "state": "open", "flags": 1, "front": True, "others": 0}}
        self.door_states = {5: "open"}
        return self.doors_near
    boxes = {9: ((3.0, 3.0, 0.8), 0.0, (1.0, 2.6, 2.0), 0xffff), 12: ((-2.0, 6.0, 0.8), 0.0, (1.2, 0.8, 2.0), 0xffff)}
    got = []
    with put_back():
        level.LevelAnswer.read_doors = read_doors
        for most in (doors.DOOR_LEAVES, 0):
            change(DOOR_LEAVES=most)
            got.append(fire_world_run(watcher=OwnWatcher, kind=OwnWorld, boxes=boxes, foe=(50.0, 50.0, 1.0), limit=120.0))
    (w, lv), (w2, lv2) = got
    assert w.passed and w.passed[0][0] == 9 and 1 <= lv.leaves[lv.passed[0]]["pushes"] <= doors.DOOR_LEAVES, (
        w.passed, lv.leaves, w.unit(), [r["what"] for r in lv.rows][-8:])
    assert not w2.passed and lv2.state == "inside" and not any(q["pushes"] for q in lv2.leaves.values()), (w2.passed, lv2.state, w2.unit())
    return "volume 9's wait passed at %.0f s after %d pushes on into it; without them it stood for good" % (
        w.passed[0][1], lv.leaves[lv.passed[0]]["pushes"])


@check
def level_doors():
    """The doors near the unit, read as the game's machine update keeps them: how far open, the flags, on which side the unit
    stands, who else is within its radius; a row each time a door's state changes; a machine that is no door is left out, a
    door out of reach counted with no rows; the report says what the flags mean."""
    # the tables the doors are read through have their addresses with no watch that names one; a map that lacks one is no fault
    with scratch_folder() as d:
        path = os.path.join(d, "image.map")
        with open(path, "w") as f:
            f.write("".join(" 0001:0000%04x       ?%s@@3PAXA       00%06x     a.obj\n" % (16 * k, name, 0x402000 + 16 * k)
                            for k, name in enumerate(["g_object_headers", "g_tag_instances"])))
        w = memory.Watcher(os.path.join(d, "image.exe"), path, [])
    assert w.addresses == {"g_object_headers": 0x402000, "g_tag_instances": 0x402010} and not w.missing(), (w.addresses, w.missing())

    class DoorWatcher(FightWatcher):
        """FightWatcher with four machines: the door at 1.5 3.0 (it opens at 60 s, is open from 62 s, shuts at 80 s and is
        shut from 82 s), one with no flags, a machine of another type and a far door."""
        MACHINES = {20: ([1.5, 3.0, 1.0], 0, 9), 21: ([3.0, 3.0, 1.0], 0, 0), 22: ([2.0, 2.0, 1.0], 1, 0),
                    23: ([30.0, 30.0, 1.0], 0, 0)}

        def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
            if tuple(types) == (common.OBJECT_MACHINE,):
                return [(k, common.OBJECT_MACHINE, 0x1000000 * k) for k in sorted(self.MACHINES)]
            return FightWatcher.objects(self, types, most)

        def record(self, step, handle):
            assert step == "!", step
            return 0x80000000 + 0x1000 * (handle & 0xffff)

        def read_at(self, address, size):
            if address >= 0x80000000:
                k, at = (address - 0x80000000) >> 12, address & 0xfff
                says = {"type": self.MACHINES[k][1], "radius": 0.0 if k == 21 else 2.5, "seconds": 3.0}
                return next(struct.pack(form, says[name]) for name, offset, form in doors.MACHINE_DEFINITION if offset == at)
            if address < 0x1000000:
                return FightWatcher.read_at(self, address, size)
            k, t = address >> 24, self.world.t
            place, _, flags = self.MACHINES[k]
            open_, moving = (0.0, 0.0) if k != 20 or t < 60.0 or t >= 82.0 else (0.5, 0.5) if t < 62.0 else \
                (1.0, 0.0) if t < 80.0 else (0.5, -0.5)
            raw, a = bytearray(doors.MACHINE_SIZE), common.MACHINE_AT
            struct.pack_into("<i", raw, a["definition"], 0x00070000 + k)
            struct.pack_into("<3f", raw, a["centre"], *place)
            struct.pack_into("<f", raw, a["radius"], 0.7)
            struct.pack_into("<3f", raw, a["forward"], 0.0, -1.0, 0.0)
            struct.pack_into("<2f", raw, a["open"], open_, moving)
            struct.pack_into("<I", raw, a["flags"], flags)
            assert size == len(raw), size
            return bytes(raw)
    w, lv = fire_world_run(watcher=DoorWatcher, kind=FightWorld, foe_until=-1.0, fight=True, limit=120.0,
                           ways={"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {}})
    door_rows = dict((str(d["object"]), d) for d in lv.summary()["doors"])
    assert sorted(door_rows) == ["20", "21", "23"] and not door_rows["23"]["rows"] and door_rows["20"]["flags"] == 9 and door_rows["20"]["radius"] == 2.5 and \
        door_rows["21"]["radius"] == 0.7 and door_rows["20"]["faces"] == -90.0, door_rows
    states = [(r[1], round(r[0])) for r in door_rows["20"]["rows"]]
    assert [q for q, _ in states] == ["shut", "opening", "open", "shutting", "shut"] and \
        all(abs(t - at) <= 1 for (_, t), at in zip(states[1:], (60, 62, 80, 82))), states
    assert [r[1] for r in door_rows["21"]["rows"]] == ["shut"] and door_rows["20"]["rows"][0][4] == "front", door_rows
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "does not open by itself, shut to a player's unit on its front side; flags 0x9" in text and \
        "opens by itself to any unit; flags 0x0" in text and \
        "The level's doors read: 3; 1 do not open by themselves, 0 stay shut" in text and "2 came near" in text, text
    return "3 doors of 4 machines, 2 of them near, one's 5 states in turn, flags and side told"
