"""Test how the level answer waits at shut doors, resumes a route and deals with units that hold doors open.

Start with door_run() for walks along a route. The next tests cover an enemy or the player holding
a door open. Start with DoorWatcher for the checks that read machine records, report door states
and find the tables in the program's map."""

import math
import os
import struct

from winplay import geometry, memory
from winplay.player import common, doors, level
from winplay.tests.support import change, check, put_back, scratch_folder
from winplay.tests.worlds import first_walk, last_rows, level_report_text, script_call, stand_in_ways
from winplay.tests.level_worlds import WallWorld, level_world_run, waiting_thread
from winplay.tests.fight_worlds import FightWatcher, FightWorld, FireWorld, SquadWorld, UnitWatcher, fire_world_run


@check
def door_motion_limits():
    """Motion takes priority at the end stops. Only a stationary door can be fully open or shut."""
    lv = doors.Doors()
    lv.fresh()
    for fraction, moving, state in ((0, 1, "opening"), (1, -1, "shutting"), (-1, 0, "shut"), (2, 0, "open"),
                                    (0.5, 0, "part open"), (math.nan, 0, "part open"), (0, math.nan, "part open")):
        assert doors.door_state(fraction, moving) == state
        door = {"index": 5, "state": state, "centre": [1, 0, 0]}
        lv.doors_near[5], lv.door_states[5] = door, state
        ahead = lv.door_ahead([0, 0, 0], [2, 0, 0])
        assert ahead is (door if state in ("shut", "shutting") else None), state


class DoorWorld(WallWorld):
    """WallWorld whose wall at x 4 is a door: it opens once the player has been within REACH of its middle for LATE seconds
    in a row, and never without."""
    late, reach = 22.0, 1.2

    def __init__(self, *args, **kw):
        self.beside, self.opened = None, None
        WallWorld.__init__(self, *args, **kw)

    def read(self):
        near = geometry.flat(self.unit(), (4.0, 0.0)) <= self.reach
        if not near:
            self.beside = None
        elif self.beside is None:
            self.beside = self.t
        if self.opened is None and self.beside is not None and self.t - self.beside >= self.late:
            self.opened, self.walls = self.t, []
        WallWorld.read(self)


class OpenedWorld(DoorWorld):
    """DoorWorld whose door is opened by something else, AT so many seconds."""
    late, at = 1e9, 1e9

    def read(self):
        if self.opened is None and self.t >= self.at:
            self.opened, self.walls = self.t, []
        DoorWorld.read(self)


DOOR_RADIUS = 1.5
UNIT_RADIUS = 0.4


def record_door(answer, second, centre, away, state, flags, others=0):
    """Give the level answer a single nearby door and return the doors it sees this second."""
    answer.doors_near = {5: {
        "index": 5, "second": second, "centre": centre, "away": away, "radius": DOOR_RADIUS,
        "open": float(state == "open"), "state": state, "flags": flags, "front": True, "others": others}}
    answer.door_states = {5: state}
    return answer.doors_near


def door_run(world, way, limit, read=True, **lines):
    """A walk along WAY to volume 9, which lies behind the door of WORLD at x 4: (the world, the answer, the way's row in the
    report, what the report's rows say). READ: whether the answer reads the door; LINES: more of the way file."""
    def read_doors(self, second):
        world = self.watcher.world
        unit = world.unit()
        centre = [4.0, 0.0, unit[2] + 0.3]
        self.door_places[5] = centre.copy()
        if not read:
            self.doors_near, self.door_states = {}, {}
            return self.doors_near
        state = "shut" if world.opened is None else "open"
        return record_door(self, second, centre, geometry.flat(unit, centre), state, flags=0)

    with put_back():
        level.LevelAnswer.read_doors = read_doors
        boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), common.VOLUME_NONE)}
        ways = stand_in_ways({9: way}, file="a way")
        ways.update(lines)
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=world, ways=ways,
                               walls=(((4.0, -30.0), (4.0, 30.0)),))
        return w, a.level, first_walk(a), [r["what"] for r in a.level.rows]


RUN_WAY = [[1.0, 0.0, 0.0], [2.2, 0.0, 0.0], [3.5, 0.0, 0.0], [4.1, 0.0, 0.0], [5.2, 0.0, 0.0], [7.0, 0.0, 0.0]]


@check
def level_door_wait():
    """Checks that the unit waits beside a shut door and walks on when it opens, without losing its place on the way.
    No long push takes it across the shut door on a run. Without the door reads, failed pushes take it back."""
    w, lv, walk, rows = door_run(DoorWorld, RUN_WAY, 140.0, runs=[9])
    assert lv.watcher.world is w and lv.ways["file"] == "a way" and lv.ways["runs"] == [9]
    assert w.passed and w.opened and walk["backs"] == 0 and walk["failed"] <= 2 and walk["doors"][0][0] == 5 and \
        20.0 <= walk["doors"][0][2] <= doors.DOOR_WAIT and any("a shut door" in q for q in rows), (
            w.passed, w.opened, walk, rows[-8:])
    # No push over several places leads across the door while it is shut. Place 4 of RUN_WAY is the first behind it.
    # Each row for such a push gives the first and last places it covers.
    first_behind_door = 4
    crossing = []
    for row in lv.rows:
        text = row["what"]
        if row["run second"] < w.opened and "in one push" in text:
            places = text.split("places ", 1)[1]
            last_place = int(places.split(" to ", 1)[1].split(" of ", 1)[0])
            if last_place >= first_behind_door:
                crossing.append(text)
    assert not crossing, crossing
    unread, _, unread_walk, _ = door_run(DoorWorld, RUN_WAY, 140.0, read=False, runs=[9])
    assert "doors" not in unread_walk and unread_walk["failed"] >= 3 and unread_walk["backs"] >= 1, (
        unread.passed, w.passed, unread_walk)
    return "open %.1f s after the unit came, passed at %.0f s with %d failed pushes; without the rule %d failed, %d step back" % (
        walk["doors"][0][2], w.passed[0][1], walk["failed"], unread_walk["failed"], unread_walk["backs"])


@check
def level_door_never():
    """A shut door that never opens is waited for DOOR_WAIT seconds, then the way is pushed at, stepped back on and left; once
    something else opens it the way is walked again."""
    w, _, walk, rows = door_run(OpenedWorld, RUN_WAY, 140.0, runs=[9])
    assert not w.passed and w.opened is None and doors.DOOR_WAIT - 2.0 <= walk["doors"][0][2] <= doors.DOOR_WAIT and \
        walk["backs"] >= 1, (w.passed, walk, rows[-8:])
    late, _, _, rows = door_run(type("Late", (OpenedWorld,), {"at": 190.0}), RUN_WAY, 260.0, runs=[9])
    assert late.passed and 190.0 < late.passed[0][1] < 240.0 and any(
        "was left at is open: gone for again" in q for q in rows), (late.passed, rows[-12:])
    return "left after %.0f s; opened at 190 s, passed at %.0f s" % (walk["doors"][0][2], late.passed[0][1])


@check
def level_door_stand():
    """Check that a stand, in which the unit stays put while a script goes on, ends when a shut door opens.
    The unit stands for script 44. It had left the way to volume 9, which script 40 waits for, at door 5. Once that door is
    open the unit goes for volume 9 again."""
    _, lv, _, _ = door_run(DoorWorld, RUN_WAY, 30.0)
    # Script 44 waits for a device group's value to exceed zero. Only script 40's door changes.
    greater_than, group_value = 15, 259
    device_argument = ("value", 18, 0)
    real_zero = ("value", 6, 0)
    condition = script_call(greater_than, script_call(group_value, device_argument), real_zero)
    active_wait = waiting_thread(0x002c0000, 44, condition)
    for state, over in (("shut", False), ("open", True)):
        lv.passed, lv.left, lv.stand_for, lv.stand_doing = [(44, 23)], {(40, 9)}, [44, 300.0], None
        lv.shut_out, lv.door_states, lv.current_way = {9: 5}, {5: state}, None
        own = lv.stand_by([active_wait], [(40, 9)], 310.0, None)
        if over:
            assert own == [(40, 9)] and lv.stand_for is None and not lv.left, (state, own)
        else:
            assert own is None and lv.stand_for, (state, own)
    return "over once it is open"


class FarthestWorld(OpenedWorld):
    """OpenedWorld that notes how far the unit came while the door was shut: ahead, and to the side."""
    most, side = 0.0, 0.0

    def read(self):
        OpenedWorld.read(self)
        if self.opened is None:
            self.most, self.side = max(self.most, self.unit()[0]), max(self.side, self.unit()[1])


@check
def level_stay():
    """A way file's "stay" line: while a door across the way after the named place is shut the unit goes no further than that
    place, pushes at nothing, and walks on once the door opens; without the line it goes up to the shut door; and a door that
    never opens keeps it back for STAY_MOST seconds only. On a way that goes past the place twice, aside to a switch and
    back, it is kept the last time."""
    way, stay = [[1.0, 0.0, 0.0], [2.0, 0.0, 0.0], [3.2, 0.0, 0.0], [5.0, 0.0, 0.0], [7.0, 0.0, 0.0]], {9: [1.0, 0.0, 0.0]}
    later = type("Late", (FarthestWorld,), {"at": 90.0})
    w, _, walk, rows = door_run(later, way, 160.0, stays=stay)
    assert w.passed and w.passed[0][1] > 90.0 and w.most < 2.0 and walk["failed"] == 0, (w.passed, w.most, walk, rows[-8:])
    assert any("the unit stays at place 1 of it" in q for q in rows) and any(
        "on from place 1 of the way: no shut door lies across it" in q for q in rows), rows[-12:]
    no_line, _, _, rows = door_run(later, way, 160.0, stays={})
    assert no_line.most > 2.5 and not any("the unit stays at" in q for q in rows), (no_line.most, rows[-8:])
    twice_past, _, _, rows = door_run(later, [way[0], [1.5, 2.0, 0.0], [0.0, 1.5, 0.0]] + way, 160.0, stays=stay)
    assert twice_past.passed and twice_past.passed[0][1] > 90.0 and twice_past.most < 2.0 and twice_past.side > 1.5 and \
        any("the unit stays at place 4 of it" in q for q in rows), (
            twice_past.passed, twice_past.most, twice_past.side, rows[-12:])
    with put_back():
        change(STAY_MOST=30.0)
        timed_out, _, _, rows = door_run(FarthestWorld, way, 160.0, stays=stay)
    assert timed_out.most > 2.5 and any("on from place 1 of the way: stood 30 s" in q for q in rows), (
        timed_out.most, rows[-12:])
    return "kept back %.1f from the door till it opened, passed at %.0f s; without the line %.1f from it" % (
        4.0 - w.most, w.passed[0][1], 4.0 - no_line.most)


def restore_door_wait(world, saved):
    """Undo passage of volume 9 if the unit entered it before the door was clear."""
    if saved[:1] == [9] and world.waits[:1] != [9]:
        world.waits = saved
        world.passed = [q for q in world.passed if q[0] != 9]


@check
def level_door_hunt():
    """Check that the unit pursues an enemy holding a door open and returns to the volume to pass the script's wait.
    The rule allows pursuit after DOOR_HUNT_AFTER seconds in the box. This test checks that pursuit starts
    once. With nobody in reach of the door or fighting turned off, the unit stays in the box."""
    class ShutWorld(SquadWorld):
        """Volume 9's wait passes once the unit is in its box and the enemy at the door is gone."""
        def read(self):
            keep = list(self.waits)
            SquadWorld.read(self)
            if self.foe_gone is None:
                restore_door_wait(self, keep)

    def go(others, fight=True, limit=120.0):
        def read_doors(self, second):
            return record_door(self, second, [3.0, 9.0, 1.3], 5.0, "open", doors.DOOR_NOT_ITSELF, others)

        def holders(self, door):
            return [{"index": 2, "kind": 0, "body": 1.0, "peace": False, "from door": 1.6}][:others]
        with put_back():
            level.LevelAnswer.read_doors, level.LevelAnswer.door_holders = read_doors, holders
            return fire_world_run(watcher=FightWatcher, kind=ShutWorld, foe_until=1e9, fight=fight, foe=(3.0, 10.5, 1.0),
                                  shield=0.0, limit=limit)
    w, lv = go(1, limit=200.0)
    rows = [r["what"] for r in lv.rows]
    begun = [r["run second"] for r in lv.rows if "left, 1.60 from the door): gone for" in r["what"]]
    assert w.foe_gone is not None and w.passed and w.passed[0][0] == 9 and len(begun) == 1, (w.foe_gone, w.passed, rows[-14:])
    assert any("in volume 9's box and the wait goes on, a door (object 5) 5.00 away held open by object 2 (kind 0, an enemy" in q
               for q in rows), rows
    for others, fight in ((0, True), (1, False)):
        stood, lv = go(others, fight)
        assert stood.foe_gone is None and not stood.passed and not any("gone for" in r["what"] for r in lv.rows), (
            others, fight, stood.passed)
    return "in the box, after the enemy from %.0f s, it is gone at %.0f s, the wait passes at %.0f s" % (
        begun[0], w.foe_gone, w.passed[0][1])


@check
def level_door_holders():
    """Check which other units hold a door open and which ones the player fights.
    The harness counts a unit if its sphere touches or overlaps the door's sphere and its death
    flag is clear. The player's own unit is excluded. A unit with zero health can still hold
    the door open. The player treats it as an enemy only while it is marked for a finishing blow."""
    # (index, kind, where, its sphere, its body, its team, flags). Only bit 2 marks a unit dead.
    units = [(1, 0, 0.5, 0.5, 1.0, 0, 0), (2, 0, 1.9, 0.5, 0.0, 3, 0), (3, 0, 0.6, 0.5, 0.0, 3, 4), (4, 0, 2.1, 0.5, 1.0, 3, 0),
             (6, 1, 2.8, 1.5, 1.0, 1, 0x102)]

    class Near:
        UNIT_STRIDE = 0x1000

        def objects(self, kinds=(0, 1)):
            return [(i, kind, i * self.UNIT_STRIDE) for i, kind, *_ in units]

        def read_at(self, address, size):
            index, offset = divmod(address, self.UNIT_STRIDE)
            _, _, at, radius, body, team, flags = next(q for q in units if q[0] == index)
            raw = bytearray(0x200)
            struct.pack_into("<4f", raw, memory.UNIT_CENTRE, at, 0.0, 0.0, radius)
            struct.pack_into("<f", raw, common.OBJECT_VITALITY + 8, body)
            struct.pack_into("<H", raw, doors.UNIT_DEAD_FLAG[0], flags)
            struct.pack_into("<h", raw, common.OBJECT_TEAM, team)
            return bytes(raw[offset:offset + size])
    _, lv = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=-1.0, fight=True, limit=30.0)
    lv.watcher, lv.vital = Near(), {"team": 1}
    lv.watch_value = lambda spec: 1 if spec == common.PLAYER_UNIT_HANDLE else 0b10
    who = lv.door_holders({"centre": [0.0, 0.0, 0.0], "radius": DOOR_RADIUS})
    assert [(o["index"], o["body"], o["peace"]) for o in who] == [(2, 0.0, False), (6, 1.0, True)], who
    o = {"index": 2, "kind": 0, "peace": False, "body": 0.0, "distance": 2.0, "height": 0.0}
    lv.let_be, lv.finish = {}, set()
    assert not lv.enemy(o)
    lv.finish = {2}
    assert lv.enemy(o)
    return "2 of 5 units hold it"


@check
def level_leave_door():
    """Checks that the player's unit moves farther into the volume to get out of the door's reach and pass the wait.
    The initial walk ends just inside the volume, within the door's reach. Without the rule the unit stands there."""
    door = [3.0, 0.4, 1.3]

    class OwnWorld(FireWorld):
        """Volume 9's wait passes once the unit is in its box and out of the door's reach for 2 s.
        The reach is 1.9: the door's radius of 1.5 and the unit's own of 0.4."""
        clear = None

        def read(self):
            keep = list(self.waits)
            FireWorld.read(self)
            if math.dist(self.unit(), door) <= DOOR_RADIUS + UNIT_RADIUS:
                self.clear = None
            elif self.clear is None:
                self.clear = self.t
            if self.clear is None or self.t - self.clear < 2.0:
                restore_door_wait(self, keep)

    class OwnWatcher(UnitWatcher):
        def read_at(self, address, size):
            if self.split_address(address)[1] == memory.UNIT_CENTRE + 12 and size == 4:
                return struct.pack("<f", UNIT_RADIUS)
            return UnitWatcher.read_at(self, address, size)

    def read_doors(self, second):
        return record_door(self, second, door, 2.0, "open", doors.DOOR_NOT_ITSELF)

    boxes = {9: ((3.0, 3.0, 0.8), 0.0, (1.0, 2.6, 2.0), common.VOLUME_NONE),
             12: ((-2.0, 6.0, 0.8), 0.0, (1.2, 0.8, 2.0), common.VOLUME_NONE)}
    got = []
    with put_back():
        level.LevelAnswer.read_doors = read_doors
        for most in (doors.DOOR_LEAVES, 0):
            change(DOOR_LEAVES=most)
            got.append(fire_world_run(watcher=OwnWatcher, kind=OwnWorld, boxes=boxes, foe=(50.0, 50.0, 1.0), limit=120.0))
    (w, lv), (w2, lv2) = got
    assert w.passed and w.passed[0][0] == 9 and 1 <= lv.leaves[lv.passed[0]]["pushes"] <= doors.DOOR_LEAVES, (
        w.passed, lv.leaves, w.unit(), last_rows(lv, 8))
    assert not w2.passed and lv2.state == "inside" and not any(q["pushes"] for q in lv2.leaves.values()), (w2.passed, lv2.state, w2.unit())
    return "volume 9's wait passed at %.0f s after %d pushes on into it; without them it stood for good" % (
        w.passed[0][1], lv.leaves[lv.passed[0]]["pushes"])


def door_motion(machine, second):
    """Return the open fraction and speed of the moving door (20) or a stationary machine."""
    if machine != 20 or second < 60.0 or second >= 82.0:
        return 0.0, 0.0
    if second < 62.0:
        return 0.5, 0.5
    if second < 80.0:
        return 1.0, 0.0
    return 0.5, -0.5


class DoorWatcher(FightWatcher):
    """FightWatcher with four machines: the door at 1.5 3.0 (it opens at 60 s, is open from 62 s, shuts at 80 s and is
    shut from 82 s), one with no flags, a machine of another type and a far door.
    MACHINES: {index: (place, type, flags)}. The flags 9 are DOOR_NOT_ITSELF and DOOR_ONE_SIDE_PLAYER of player/doors.py."""
    MACHINE_STRIDE = 0x1000000
    DEFINITION_BASE, DEFINITION_STRIDE = 0x80000000, 0x1000
    MACHINES = {20: ([1.5, 3.0, 1.0], 0, 9), 21: ([3.0, 3.0, 1.0], 0, 0), 22: ([2.0, 2.0, 1.0], 1, 0),
                23: ([30.0, 30.0, 1.0], 0, 0)}

    def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
        if tuple(types) == (common.OBJECT_MACHINE,):
            return [(k, common.OBJECT_MACHINE, self.MACHINE_STRIDE * k) for k in sorted(self.MACHINES)]
        return FightWatcher.objects(self, types, most)

    def record(self, step, handle):
        assert step == "!", step
        return self.DEFINITION_BASE + self.DEFINITION_STRIDE * (handle & 0xffff)

    def read_at(self, address, size):
        if address >= self.DEFINITION_BASE:
            k, at = divmod(address - self.DEFINITION_BASE, self.DEFINITION_STRIDE)
            says = {"type": self.MACHINES[k][1], "radius": 0.0 if k == 21 else 2.5, "seconds": 3.0}
            return next(struct.pack(form, says[name]) for name, offset, form in doors.MACHINE_DEFINITION if offset == at)
        if address < self.MACHINE_STRIDE:
            return FightWatcher.read_at(self, address, size)
        k, t = address // self.MACHINE_STRIDE, self.world.t
        place, _, flags = self.MACHINES[k]
        raw, a = bytearray(doors.MACHINE_SIZE), common.MACHINE_AT
        struct.pack_into("<i", raw, a["definition"], 0x00070000 + k)
        struct.pack_into("<3f", raw, a["centre"], *place)
        struct.pack_into("<f", raw, a["radius"], 0.7)
        struct.pack_into("<3f", raw, a["forward"], 0.0, -1.0, 0.0)
        struct.pack_into("<2f", raw, a["open"], *door_motion(k, t))
        struct.pack_into("<I", raw, a["flags"], flags)
        assert size == len(raw), size
        return bytes(raw)


@check
def level_doors():
    """The doors near the unit, as the harness reports them: how far open, the flags, on which side the unit
    stands, how many others with positive body strength have their centers within the radius; a row each time
    a door's state changes; a machine that is no door is left
    out, a door out of reach counted with no rows; the report says what the flags mean."""
    assert [door_motion(20, t) for t in (60, 62, 80, 82)] == [(0.5, 0.5), (1.0, 0.0), (0.5, -0.5), (0.0, 0.0)]
    _, lv = fire_world_run(watcher=DoorWatcher, kind=FightWorld, foe_until=-1.0, fight=True, limit=120.0,
                           ways=stand_in_ways({}))
    door_rows = dict((str(d["object"]), d) for d in lv.summary()["doors"])
    assert sorted(door_rows) == ["20", "21", "23"] and not door_rows["23"]["rows"] and door_rows["20"]["flags"] == 9 and \
        door_rows["20"]["radius"] == 2.5 and door_rows["21"]["radius"] == 0.7 and door_rows["20"]["faces"] == -90.0, door_rows
    states = [(r[1], round(r[0])) for r in door_rows["20"]["rows"]]
    assert [q for q, _ in states] == ["shut", "opening", "open", "shutting", "shut"] and \
        all(abs(t - at) <= 1 for (_, t), at in zip(states[1:], (60, 62, 80, 82))), states
    assert [r[1] for r in door_rows["21"]["rows"]] == ["shut"] and door_rows["20"]["rows"][0][4] == "front", door_rows
    text = level_report_text(lv.summary(), lv.rows)
    assert "does not open by itself, shut to a player's unit on its front side; flags 0x9" in text and \
        "opens by itself to any unit; flags 0x0" in text and \
        "The level's doors read: 3; 1 do not open by themselves, 0 stay shut" in text and "2 came near" in text, text
    return "3 doors of 4 machines, 2 of them near, one's 5 states in turn, flags and side told"


@check
def door_tables():
    """Check that the watcher finds the tables it needs to read doors, the object headers and the tag instances, in the
    program's map even when no watch names them.
    The watcher accepts a map that lacks an optional table."""
    with scratch_folder() as d:
        path = os.path.join(d, "image.map")
        with open(path, "w") as f:
            f.write("".join(" 0001:0000%04x       ?%s@@3PAXA       00%06x     a.obj\n" % (16 * k, name, 0x402000 + 16 * k)
                            for k, name in enumerate(["g_object_headers", "g_tag_instances"])))
        w = memory.Watcher(os.path.join(d, "image.exe"), path, [])
    assert w.addresses == {"g_object_headers": 0x402000, "g_tag_instances": 0x402010} and not w.missing(), (w.addresses, w.missing())
    return "2 addresses"
