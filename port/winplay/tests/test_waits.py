"""port/winplay/tests/test_waits.py checks how the player answers a level's script waits.

Start with level_answer for the choice between volumes. level_stand checks when the player stays put.
level_out and level_out_no_way check waits that require the player to stay outside a volume.
level_endless checks which waits the player can ignore.
way_fall_joined checks where the player rejoins a climbing route after a fall."""

import os

from winplay import geometry, player_report
from winplay.player import scripts_read, stands, waits
from winplay.player.common import LEVEL_SLEEP_UNTIL, VOLUME_NONE
from winplay.player.scripts_read import LEVEL_ALL, LEVEL_BLOCK, LEVEL_BOOLEAN, LEVEL_NOT
from winplay.player.structures import LEVEL_EQUAL
from winplay.tests.support import HERE, capture, change, check, put_back
from winplay.tests.stage import Stage
from winplay.tests.worlds import (
    BOX_BEYOND_DOOR, CURRENT_STRUCTURE, DEFAULT_BOXES, IF, OBJECT_LIST, PLAYER_UNITS, SHORT_INTEGER,
    VOLUME_HAS_ALL, VOLUME_HAS_ANY, VolumeWorld, first_walk_in, level_report_text, read_machine_at, script_call,
    script_volume_test, stand_in_ways, structure_comparison, way_to_door)
from winplay.tests.level_worlds import (
    LevelWorld, StandWorld, answer_of, level_world_run, play, still_answer, waiting_thread)


def stand_world_run(limit=400.0, waits=(9, "machine", 15), also=(42, 12), **world):
    """Run level_world_run() in a StandWorld. Return the world and the ViewAnswer, whose level attribute holds the
    level answer. WAITS lists the steps that script 40 waits for in turn. ALSO is another script's wait,
    (script, volume), which lasts the whole run."""
    boxes = {9: DEFAULT_BOXES[9],
             12: ((1.0, 4.5, 0.8), 0.0, (1.0, 1.0, 2.0), VOLUME_NONE),
             15: ((7.0, 3.0, 0.8), 0.0, (1.0, 1.0, 2.0), VOLUME_NONE)}
    return level_world_run(limit, boxes, waits, also=also, kind=StandWorld, **world)


@check
def wait_changes_side():
    """A new test can reverse which side of the same box the script wants."""
    lv = still_answer()
    inside = script_volume_test(9)
    outside = script_call(LEVEL_NOT, inside)
    for expr, expected in ((outside, {(40, 9)}), (inside, set())):
        assert lv.note_waits([waiting_thread(1, 40, expr)], 1) == [(40, 9)]
        assert lv.outs == expected


@check
def stand_thread_changes():
    """Only an open stand for this script can end. A missing thread and a finished thread give different reports."""
    lv = still_answer()
    rows = []
    lv._row = lambda second, what, r: rows.append(what)
    finished = waiting_thread(1, 40, script_volume_test(9))._replace(sleep=waits.SLEEP_FINISHED)
    lv.stand_for = (40, 0)
    assert lv.stand_by([], [], 1, None) == [] and not rows
    other = {"script": 42, "from": 0, "to": None}
    lv.stands.append(other)
    lv.stand_for = (40, 1)
    assert lv.stand_by([finished], [], 2, None) == [] and other["to"] is None
    assert rows == ["no stand: script 40's thread has finished"]
    lv.stand_for = (40, 2)
    assert lv.stand_by([finished], [(40, 9)], 3, None) == [(40, 9)] and len(rows) == 1
    stand = {"script": 40, "from": 3, "to": None}
    lv.stands.append(stand)
    lv.stand_for = (40, 3)
    assert lv.stand_by([finished], [], 4, None) == [] and stand["to"] == 4
    assert rows[-1] == "the stand ends: script 40's thread has finished"
    lv.stand_for = (40, 4)
    assert lv.stand_by([], [], 5, None) == [] and len(rows) == 2 and stand["to"] == 4


@check
def level_stand():
    """Check when --answer-level keeps the player still for the script whose volume the player just entered.
    After volume 9, script 40 waits for a distant machine that moves only while the player stays put.
    The player waits for it, then visits script 40's volume 15 before script 42's nearer volume 12.
    Check that the report records the stop.
    If the script waits only for a global, the player waits LEVEL_STAND_GLOBAL seconds before walking
    to the other script's volume. With LEVEL_STAND_MOST set to zero, the player walks to volume 12
    and the machine stops."""
    w, a = stand_world_run(seconds=20.0)
    lv = a.level
    s = lv.summary()
    assert w.passed_waits() == [9, "machine", 15], w.passed
    assert w.reads_away == 0, w.reads_away
    assert [(h["script"], h["index"]) for h in lv.hops][:3] == [(40, 9), (40, 15), (42, 12)], lv.hops
    st = s["stands"]
    assert st and st[0]["script"] == 40 and st[0]["to"] is not None and \
        st[0]["why"] == "script 40 waits for volume 15" and "waits on function 18" in st[0]["doing"], st
    assert st[0]["from"] <= w.passed[0][1] + 8.0 and st[0]["to"] >= w.passed[1][1], (st, w.passed)
    text = level_report_text(s, lv.rows)
    assert "Stood for script 40 from" in text and "waits on function 18" in text, text
    # the script's thread ends with its wait: no stand, the other script's volume next
    w, a = stand_world_run(waits=(9,), limit=200.0)
    st = a.level.summary()["stands"]
    assert not st and a.level.stand_for is None and \
        [(h["script"], h["index"]) for h in a.level.hops][:2] == [(40, 9), (42, 12)], (st, a.level.hops)
    # a wait for nothing but a script global, which the other script sets once the player is in its volume:
    # there after LEVEL_STAND_GLOBAL seconds, not LEVEL_STAND_MOST
    w, a = stand_world_run(on_global=True, limit=250.0)
    st = a.level.summary()["stands"]
    assert w.passed_waits()[:2] == [9, "machine"] and "script global only" in st[0]["why"] and \
        abs(st[0]["to"] - st[0]["from"] - waits.LEVEL_STAND_GLOBAL) <= 4.0, (w.passed, st)
    # without the stand: the walk to the other script's volume stops the machine
    with put_back():
        change(LEVEL_STAND_MOST=0.0)
        w, a = stand_world_run(limit=150.0, seconds=20.0)
    passed = w.passed_waits()
    assert w.reads_away > 0 and passed[:1] == [9] and "machine" not in passed, (w.reads_away, w.passed)
    reads_away = w.reads_away
    # a look round: the machine moves only while the view points back the way the player came; after LEVEL_STAND_LOOK seconds
    # of the stand the view is turned a step at a time, the player still standing, and the machine's wait passes
    w, a = stand_world_run(limit=700.0, seconds=20.0, facing=180.0)
    st = a.level.summary()["stands"]
    assert w.passed_waits() == [9, "machine", 15] and w.reads_away == 0 and st[0].get("looks", 0) >= 2 and \
        st[0]["to"] - st[0]["from"] >= stands.LEVEL_STAND_LOOK, (w.passed, w.reads_away, st)
    text = level_report_text(a.level.summary(), a.level.rows)
    assert "turns of the view in a look round" in text and \
        any("a look round" in r["what"] for r in a.level.rows), text
    looks = st[0]["looks"]
    # a wait on the level's structure index: no stand, the other script's volume next, and the structure's wait passes there
    w, a = stand_world_run(waits=(9, "structure"), limit=200.0)
    st = a.level.summary()["stands"]
    assert w.passed_waits() == [9, "structure"] and not st and \
        [(h["script"], h["index"]) for h in a.level.hops][:2] == [(40, 9), (42, 12)], (w.passed, st, a.level.hops)
    assert scripts_read.expr_calls(structure_comparison(2)) == {LEVEL_EQUAL, CURRENT_STRUCTURE}
    return "the machine passed with the player stood; volume 15 before 12; a thread's end; without the stand %d " \
        "reads away; a look round of %d turns; no stand for the structure's wait" % (reads_away, looks)


@check
def level_answer():
    """Check that --answer-level visits the nearest volume a script waits for after the volume answer sees another level.
    The player waits through the opening scene, when the camera is far from the player's unit.
    The player walks straight into the nearest box and stays until its script stops testing it.
    The player then visits the next box. A distant volume has a wait throughout the run.

    In this test the innermost frame's expression calls function 33 or 34 on a constant volume index.
    The thread must also have a sleep-until call among its frames. A thread asleep in a block does
    not qualify just because later statements in the block test volumes."""
    default, _ = level_world_run(limit=0.0)
    assert default.boxes == LevelWorld([0.0, 0.0, 1.6], DEFAULT_BOXES, ()).boxes, default.boxes
    boxes = {**DEFAULT_BOXES, 14: ((40.0, 40.0, 0.8), 0.0, (2.0, 2.0, 2.0), VOLUME_NONE)}
    w, a = level_world_run(boxes=boxes, also=(42, 14))
    lv = a.level.summary()
    hops = lv["hops"]
    assert w.passed_waits() == [9, 12] and lv["passed"] == [[40, 9], [40, 12]], (w.passed, hops, a.level.rows[-8:])
    assert [(h["script"], h["index"]) for h in hops][:2] == [(40, 9), (40, 12)] and all(
        h["passed at"] is not None and h["inside at"] is not None and h["nearest"] <= 1.0 for h in hops[:2]), hops
    assert [42, 14, 56.57] in lv["distances"] and [40, 9, 3.61] in lv["distances"], lv["distances"]
    first_push = min(r["run second"] for r in a.level.rows if r.get("moved") is not None or r.get("turned") is not None)
    assert min(first_push, hops[0]["view at"], hops[0]["read at"]) >= w.scene_end, (first_push, hops[0])
    waits = {(x["script"], tuple(x["volumes"])): x for x in lv["waits"]}
    assert sorted(waits) == [(40, (9,)), (40, (12,)), (42, (14,))] and \
        "(function 34)[0x9, ? (function 500)]" in waits[(40, (9,))]["expression"], lv["waits"]
    text = level_report_text(lv, a.level.rows)
    assert "Script 40's wait for volume 9" in text and "passed at" in text and "script 40, function 2 (volume 9)" \
        in text, text
    never = dict(hops[0], **{"inside at": None, "passed at": None, "nearest": 4.21})
    text = "\n".join(player_report.level_text(dict(lv, hops=[never])))
    assert "never inside (the unit's center 4.21 from its middle at the nearest); not passed" in text, text
    return "two waits passed in turn (at %s s), %d walks" % (" and ".join("%.0f" % p[1] for p in w.passed), lv["walks"])


@check
def level_nothing_to_do():
    """A volume on an object and one the level lacks are left alone, and without a wait there is no push. A fault of the level
    answer's own ends it, not the run."""
    for boxes, waits, alone in (({9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 7)}, (9, 33), [[40, 9]]),
                                (None, (33,), [[40, 33]]), (None, (), [])):
        _, a = level_world_run(limit=120.0, waits=waits, boxes=boxes)
        s = a.level.summary()
        assert s["left alone"] == alone and not s["hops"] and s["walks"] == 0 and s["turns"] == 0, (waits, s)
    assert s["state at the end"] == "reading", s

    def broken(*args):
        raise RuntimeError("a made-up fault")
    w = LevelWorld([0.0, 0.0, 1.6], {}, (9,))
    lv = answer_of(w)
    lv.read = broken
    play(w, lv, 1.0)
    assert lv.problem and "made-up fault" in lv.problem, lv.problem


@check
def level_options():
    """Check the options --answer-level and --level-way by dry runs. A dry run lists the level answer's settings and
    watches and names the way file. The harness refuses --answer-level without the options it needs, --level-way
    without --answer-level, and a way file that is missing or has a line that is none of a way file's."""
    dry = ("--dry-run", "--no-data")
    device_too = dry + ("--pad", "follow", "--answer-view", "--answer-device")
    level_too = device_too + ("--answer-volume", "--scripts", "--answer-level")
    with Stage() as stage:
        status, o, err = capture(stage.argv(*level_too), stage.env())
        assert status == 0, err
        for said in ('"answer_level": {"cell": 1.0, "fine": 0.5, "way": null}',
                     "a search for a way round over cells 1 wide, a finer one (0.5) near a box on another floor",
                     "g_scenario_loaded_structure:u16", "g_scenario->0x130:i32", "g_player_records->0x44->0x2c:unit",
                     "then, in another level, the level answer's"):
            assert said in o, (said, o)
        assert "the way file" not in o, o
        kept, bad = os.path.join(HERE, "ways", "level-way.txt"), os.path.join(stage.dir, "bad-way.txt")
        status, o, err = capture(stage.argv(*level_too, "--level-way", kept), stage.env())
        assert status == 0 and '"way": "level-way.txt"' in o and "the ways, holds, stand places and avoided places of the " \
            "way file level-way.txt first; a search for a way round" in o, err + o
        status, o, err = capture(stage.argv(*level_too, "--level-way", kept, "--saves-from", "saved", "--answer-revert"),
                                 stage.env())
        assert status == 0, err
        pad = next(line for line in o.splitlines() if line.startswith("gamepad:"))
        assert "the level answer's" in pad and "way file level-way.txt" in pad, pad
        assert all(word not in pad for word in ("view answer", "device answer", "volume answer", "look tests")), pad
        with open(bad, "w") as f:
            f.write("level 52\nway 7 1 2\n")
        for argv, want in ((device_too + ("--level-way", kept), "--level-way needs --answer-level"),
                           (level_too + ("--level-way", os.path.join(stage.dir, "no-such-way.txt")),
                            "--level-way: the way file cannot be read"),
                           (level_too + ("--level-way", bad), "--level-way: line 2 of bad-way.txt is no line"),
                           (device_too + ("--answer-level", "--scripts"), "--answer-level needs --answer-volume"),
                           (device_too + ("--answer-volume", "--answer-level"), "--answer-level needs --answer-volume"),
                           (dry + ("--answer-level",), "--answer-level needs --answer-view")):
            status, o, err = capture(stage.argv(*argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        assert not os.path.exists(stage.seen), "something ran"


LEVEL_ANY, SET_LIGHTS = 6, 571


class OutWorld(StandWorld):
    """StandWorld whose script 40 may wait until the player and a group are both OUT of a volume (a step ("out", volume) in
    WAITS): each test of the box under a not (function 25), an "and" (function 5) over the two. The group
    comes out of the box only while the player is out of it and within REACH of the door at DOOR, SECONDS in all (a door that
    opens for a unit beside it; REACH None: it comes out by itself). The wait passes no sooner
    than 10 s after the opening scene. INSIDE counts the reads the player was in the box during that wait."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, door=(5.0, 0.0), reach=1.2, **world):
        StandWorld.__init__(self, start, boxes, waits, scene_end=scene_end, also=also, **world)
        self.door, self.reach, self.out_s, self.inside = door, reach, 0.0, 0

    def out_of(self):
        return self.waits[0][1] if self.waits and isinstance(self.waits[0], tuple) else None

    def read(self):
        k = self.out_of()
        if k is None:
            StandWorld.read(self)
            return
        VolumeWorld.read(self)
        if self.inside_box(k):
            self.inside += 1
        elif self.reach is None or geometry.flat(self.unit(), self.door) <= self.reach:
            self.out_s += self.FRAME
        if self.out_s >= self.seconds and self.t >= self.scene_end + 10.0 and not self.inside_box(k):
            self.passed.append((self.waits.pop(0), round(self.t, 1)))

    def threads(self):
        k = self.out_of()
        if k is None:
            return StandWorld.threads(self)

        def outside(who):
            """Negate the volume test for one group of objects."""
            return script_call(LEVEL_NOT, script_volume_test(k, objects=who))

        condition = script_call(LEVEL_ALL, outside(OBJECT_LIST), outside(PLAYER_UNITS))
        return [waiting_thread(0x00280000, 40, condition)]


@check
def volumes_to_be_out_of():
    """The volumes a wait asks the player to be OUT of: those whose every test is negated."""
    inside = script_volume_test(45, VOLUME_HAS_ALL)
    outside = script_call(LEVEL_NOT, script_volume_test(45))
    nine = script_volume_test(9)
    either = script_call(LEVEL_ANY, nine, script_volume_test(8))
    for expr, out in ((script_call(LEVEL_ALL, outside, script_call(LEVEL_NOT, inside)), [45]),
                      (script_call(LEVEL_ALL, outside, inside), []),
                      (nine, []), (script_call(LEVEL_NOT, script_call(LEVEL_NOT, nine)), []),
                      (script_call(LEVEL_NOT, either), [8, 9]), (None, [])):
        assert scripts_read.volumes_out(expr) == out, (expr, out)


OUT = ("out", 25)
OUT_BOXES = {25: ((6.5, 1.5, 0.8), 0.0, (2.0, 1.6, 2.0), VOLUME_NONE), 15: BOX_BEYOND_DOOR}
OUT_WAY = stand_in_ways({25: way_to_door()})


def out_run(waits=(OUT, 15), kind=OutWorld, **kw):
    """A level whose script waits until the player is out of volume 25: the world, the level answer, what it said."""
    w, a = level_world_run(limit=300.0, boxes=OUT_BOXES, waits=waits, kind=kind, **kw)
    return w, a.level, [r["what"] for r in a.level.rows]


@check
def level_out():
    """A wait that asks the player to be OUT of a volume: the answer walks the way file's way, which ends beside the box, to
    its end and stands there until the group has come out too, never in the box. A way whose wait passes while it is walked is
    walked on to its end, for what comes next there."""
    w, lv, said = out_run(ways=OUT_WAY, seconds=20.0)
    s = lv.summary()
    walked = first_walk_in(s)
    assert w.passed_waits() == [OUT, 15] and w.inside == 0 and walked["ended"] == "walked to its end", (
        w.passed, w.inside, walked, said[-10:])
    text = level_report_text(s, lv.rows)
    assert "the player is to be out of it" in text and "standing out of volume 25" in text, text

    class NextWorld(OutWorld):
        """OutWorld whose script next waits for a machine that moves only for a unit at the way's end.
        The machine needs SECONDS in total with the player nearby. Even a zero-second wait requires a visit."""

        def read(self):
            if self.waits and self.waits[0] == "machine":
                # Even a zero-length wait requires a visit to the end of the way.
                if read_machine_at(self, (5.0, 0.0), reach=0.6) and self.left_s <= 0:
                    self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            OutWorld.read(self)

    machine = NextWorld([0.0, 0.0, 1.6], {}, ("machine",), seconds=0.0)
    machine.read()
    assert not machine.passed and machine.left_s is None, machine.passed
    machine.eye[0] = 5.0
    machine.read()
    assert not machine.waits, machine.waits

    w2, lv2, said2 = out_run((OUT, "machine", 15), NextWorld, ways=OUT_WAY, seconds=8.0, reach=None)
    walked2 = first_walk_in(lv2.summary())
    assert w2.passed_waits() == [OUT, "machine", 15] and walked2["ended"] == "walked to its end" and \
        walked2["to"] > w2.passed[0][1], (w2.passed, walked2, said2[-10:])
    return "out of volume 25 by its way, the wait passed at %.0f s; passed while walked (%.0f s) and walked to the end " \
        "(%.0f s)" % (w.passed[0][1], w2.passed[0][1], walked2["to"])


@check
def level_out_no_way():
    """With no way the unit walks up to the box and stands outside, no farther off than OUT_NEAR; one that begins in it
    walks out."""
    w, _, said = out_run(seconds=60.0, reach=None)
    stood = [x.split(", ")[1] for x in said if "standing out of volume 25" in x]        # ["1.93 from its side"]
    assert w.passed_waits() == [OUT, 15] and w.inside == 0 and len(stood) == 1 and \
        0 < float(stood[0].split()[0]) <= stands.OUT_NEAR, (w.passed, w.inside, said[-10:])
    w2, _, said2 = out_run(seconds=20.0, reach=None, start=[6.9, 1.6, 1.6])
    assert w2.passed_waits() == [OUT, 15] and w2.inside > 0 and any("out of volume 25 (" in x for x in said2), (
        w2.passed, w2.inside)
    return "from inside, walked out in %d reads" % w2.inside


@check
def way_fall_joined():
    """Check where the player rejoins a climbing way after falling off its side.
    With no later waypoint, the player returns to index 1. Index 2 is closer horizontally but higher.
    The waypoint at (4.9, 1.0) stands for one beyond a wall. It is farther away and beyond WAY_AHEAD,
    so the player still returns to index 1 even though this test has no wall.
    Adding (3.4, -0.9) instead puts index 5 within WAY_AHEAD, so the player continues there."""
    lv, pushes = still_answer(), []
    lv._push = lambda *args, **kw: pushes.append(kw.get("way_step"))
    climb = [[0.0, 0.0, 1.0], [1.0, 0.0, 1.0], [2.0, 0.0, 1.5], [3.0, 0.0, 2.0], [4.0, 0.0, 2.5]]
    here = {"unit center": [2.4, -0.9, 1.0], "point": [2.4, -0.9, 1.6], "direction": [1.0, 0.0, 0.0]}
    for more, at in (([], 1), ([[4.9, 1.0, 1.0]], 1), ([[3.4, -0.9, 1.0]], 5)):
        places = climb + more
        lv.current_way = {"volume": 25, "places": places, "runs": [False] * len(places), "at": 4, "fails": 0, "backs": 0,
                          "note": {"reached": 4, "backs": 0, "pushes": 0, "places": len(places)}}
        assert lv.follow_way(None, None, 0.0, 500.0, here), more
        way, target = pushes.pop()
        assert way is lv.current_way and way["at"] == target == at, (more, way, target)
        assert more or lv.current_way["note"]["falls"] == 1, lv.current_way


@check
def level_endless():
    """A wait whose condition can only give false (a script's look-out that goes round for ever) is no wait to go for,
    however near its volume; the others are answered, and the report tells of it.
    The booleans here have 0xff in their upper bytes, for only the low byte of a boolean counts."""
    yes, no = ("value", LEVEL_BOOLEAN, 0xffffff01), ("value", LEVEL_BOOLEAN, 0xffffff00)
    inside = script_call(VOLUME_HAS_ANY, ("value", SHORT_INTEGER, 20), script_call(PLAYER_UNITS))
    lights = script_call(IF, inside, script_call(SET_LIGHTS, yes), script_call(SET_LIGHTS, no))
    out = script_call(LEVEL_SLEEP_UNTIL, script_call(LEVEL_BLOCK, lights, no), ("value", SHORT_INTEGER, 60))
    last_inside = script_call(LEVEL_BLOCK, no, inside)
    for expr, want in ((out, True),
                       (script_call(LEVEL_SLEEP_UNTIL, last_inside, ("value", SHORT_INTEGER, 15)), False),
                       (script_call(LEVEL_SLEEP_UNTIL, inside), False),
                       (script_call(LEVEL_SLEEP_UNTIL, script_call(LEVEL_ALL, inside, no)), True),
                       (script_call(LEVEL_SLEEP_UNTIL, script_call(LEVEL_ANY, inside, no)), False),
                       (script_call(LEVEL_BLOCK, no), False), (script_call(LEVEL_SLEEP_UNTIL, no), True),
                       (script_call(LEVEL_SLEEP_UNTIL), False), (("global", 41), False), (None, False), (("...",), False)):
        assert scripts_read.condition_never_true(expr) == want, (expr, want)

    class LookOut(LevelWorld):
        reads_of_threads = 0

        def threads(self):
            self.reads_of_threads += 1
            # (one read in five finds the thread inside what it waits for)
            if self.reads_of_threads % 5 == 0:
                frame = (VOLUME_HAS_ANY, inside, 0, [VOLUME_HAS_ANY, IF, LEVEL_BLOCK, LEVEL_SLEEP_UNTIL, LEVEL_BLOCK])
            else:
                frame = (LEVEL_SLEEP_UNTIL, out, 5, [LEVEL_SLEEP_UNTIL, LEVEL_BLOCK])
            return [(0x00770003, 77, *frame)] + LevelWorld.threads(self)
    boxes = {**DEFAULT_BOXES, 20: ((0.5, 0.0, 0.8), 0.0, (4.0, 4.0, 4.0), VOLUME_NONE)}
    w, a = level_world_run(kind=LookOut, boxes=boxes)
    s = a.level.summary()
    assert w.passed_waits() == [9, 12] and [h["index"] for h in s["hops"]] == [9, 12] and \
        s["endless"] == {"77": [20]}, (w.passed, s["hops"], s["endless"])
    text = level_report_text(s, a.level.rows)
    assert "script 77's wait on volume 20 never passes" in text, text
    return "11 conditions told apart; volume 20 beside the start left out, 9 and 12 passed at %.0f and %.0f s" % (
        w.passed[0][1], w.passed[1][1])
