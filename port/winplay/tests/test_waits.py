"""port/winplay/tests/test_waits.py: which wait the unit goes for next, how long it stands, and what a set back or the next
level changes."""

import json
import os

from winplay import geometry, memory, player_report
from winplay.player import common, level, scripts_read, stands, steering, structures, waits, way_files
from winplay.tests.support import HERE, capture, change, check, put_back, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.worlds import VolumeWorld
from winplay.tests.level_worlds import BackWorld, LevelWorld, StandWorld, answer_of, level_world_run, play
from winplay.tests.fight_worlds import FightWatcher, SquadWorld, fire_world_run


def stand_world_run(limit=400.0, waits=(9, "machine", 15), also=(42, 12), **world):
    """level_world_run() with a StandWorld."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((1.0, 4.5, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             15: ((7.0, 3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    return level_world_run(limit, boxes, waits, also=also, kind=StandWorld, **world)


@check
def level_stand():
    """--answer-level's stand: once script 40's volume 9 has passed, the player stands while that script waits on a far
    machine (which moves only while the player stays put), though script 42's volume 12 is waited for nearer; then script
    40's next volume (15) comes before script 42's; the stand in the report. A script that waits for a script global only is
    stood for LEVEL_STAND_GLOBAL seconds, then another's volume is walked to. Without the stand (LEVEL_STAND_MOST at 0) the
    answer walks to volume 12 and the machine stops."""
    w, a = stand_world_run(seconds=20.0)
    lv = a.level
    s = lv.summary()
    assert [p[0] for p in w.passed] == [9, "machine", 15], w.passed
    assert w.moves == 0, w.moves
    assert [(h["script"], h["index"]) for h in lv.hops][:3] == [(40, 9), (40, 15), (42, 12)], lv.hops
    st = s["stands"]
    assert st and st[0]["script"] == 40 and st[0]["to"] is not None and \
        st[0]["why"] == "script 40 waits for volume 15" and "waits on function 18" in st[0]["doing"], st
    assert st[0]["from"] <= w.passed[0][1] + 8.0 and st[0]["to"] >= w.passed[1][1], (st, w.passed)
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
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
    assert [p[0] for p in w.passed][:2] == [9, "machine"] and "script global only" in st[0]["why"] and \
        abs(st[0]["to"] - st[0]["from"] - waits.LEVEL_STAND_GLOBAL) <= 4.0, (w.passed, st)
    # without the stand: the walk to the other script's volume stops the machine
    with put_back():
        change(LEVEL_STAND_MOST=0.0)
        w, a = stand_world_run(limit=150.0, seconds=20.0)
    assert w.moves > 0 and [p[0] for p in w.passed][:1] == [9] and "machine" not in [p[0] for p in w.passed], \
        (w.moves, w.passed)
    moves = w.moves
    # a look round: the machine moves only while the view points back the way the player came; after LEVEL_STAND_LOOK seconds
    # of the stand the view is turned a step at a time, the player still standing, and the machine's wait passes
    w, a = stand_world_run(limit=700.0, seconds=20.0, facing=180.0)
    st = a.level.summary()["stands"]
    assert [p[0] for p in w.passed] == [9, "machine", 15] and w.moves == 0 and st[0].get("looks", 0) >= 2 and \
        st[0]["to"] - st[0]["from"] >= stands.LEVEL_STAND_LOOK, (w.passed, w.moves, st)
    text = "\n".join(player_report.level_text(dict(a.level.summary(), rows=a.level.rows)))
    assert "turns of the view in a look round" in text and \
        any("standing, a look round" in r["what"] or "a look round" in r["what"] for r in a.level.rows), text
    looks = st[0]["looks"]
    # a wait on the level's structure index: no stand, the other script's volume next, and the structure's wait passes there
    w, a = stand_world_run(waits=(9, "structure"), limit=200.0)
    st = a.level.summary()["stands"]
    assert [p[0] for p in w.passed] == [9, "structure"] and not st and \
        [(h["script"], h["index"]) for h in a.level.hops][:2] == [(40, 9), (42, 12)], (w.passed, st, a.level.hops)
    assert scripts_read.expr_calls(("call", 13, None, [("call", 510, None, []), ("value", 5, 2)])) == {13, 510}
    return "the machine passed with the player stood; volume 15 before 12; a thread's end; without the stand %d " \
        "reads away; a look round of %d turns; no stand for the structure's wait" % (moves, looks)


@check
def level_answer():
    """--answer-level: once the volume answer has seen another level, the level's waits are read from its script threads (a
    test of function 33 or 34 on a constant volume, inside the innermost frame's expression of a thread with a sleep until
    among its frames. A thread sleeping in a block whose later statements test volumes is no wait). The answer waits out
    the opening scene (the camera far from the player's unit), takes the nearest of the waited volumes (a far one waits
    all the while), walks straight into its box, stands there until its script stops testing it, and answers the next."""
    w, a = level_world_run(boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                                  12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff),
                                  14: ((40.0, 40.0, 0.8), 0.0, (2.0, 2.0, 2.0), 0xffff)}, also=(42, 14))
    lv = a.level.summary()
    hops = lv["hops"]
    assert [p[0] for p in w.passed] == [9, 12] and lv["passed"] == [[40, 9], [40, 12]], (w.passed, hops, a.level.rows[-8:])
    assert [(h["script"], h["index"]) for h in hops][:2] == [(40, 9), (40, 12)] and all(
        h["passed at"] is not None and h["inside at"] is not None and h["nearest"] <= 1.0 for h in hops[:2]), hops
    assert [42, 14, 56.57] in lv["distances"] and [40, 9, 3.61] in lv["distances"], lv["distances"]
    first_push = min(r["run second"] for r in a.level.rows if r.get("moved") is not None or r.get("turned") is not None)
    assert min(first_push, hops[0]["view at"], hops[0]["read at"]) >= 20.0, (first_push, hops[0])
    waits = dict(((x["script"], tuple(x["volumes"])), x) for x in lv["waits"])
    assert sorted(waits) == [(40, (9,)), (40, (12,)), (42, (14,))] and \
        "(function 34)[0x9, ? (function 500)]" in waits[(40, (9,))]["expression"], lv["waits"]
    text = "\n".join(player_report.level_text(dict(lv, rows=a.level.rows)))
    assert "Script 40's wait for volume 9" in text and "passed at" in text and "script 40, function 2 (volume 9)" \
        in text, text
    never = dict(hops[0], **{"inside at": None, "passed at": None, "nearest": 4.21})
    text = "\n".join(player_report.level_text(dict(lv, hops=[never])))
    assert "never inside (the unit's centre 4.21 from its middle at the nearest); not passed" in text, text
    return "two waits passed in turn (at %s s), %d walks" % (" and ".join("%.0f" % p[1] for p in w.passed), lv["walks"])


@check
def level_nothing_to_do():
    """A volume on an object and one the level lacks are left alone, and without a wait there is no push. A fault of the level
    answer's own ends it, not the run."""
    for boxes, waits, alone in (({9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 7)}, (9, 33), [[40, 9]]),
                                (None, (33,), [[40, 33]]), (None, (), [])):
        _, a = level_world_run(limit=120.0, waits=waits, **({"boxes": boxes} if boxes else {}))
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
    """--answer-level's watches and settings, what it needs, and --level-way: the kept file is named in the settings; one that
    is not there is refused, and one with a line that is none of a way file's."""
    dry = ("--dry-run", "--no-data")
    device_too = dry + ("--pad", "follow", "--answer-view", "--answer-device")
    level_too = device_too + ("--answer-volume", "--scripts", "--answer-level")
    with Stage() as stage:
        status, o, err = capture(stage.argv(*level_too, "--level-tests", "34,0x30"), stage.env())
        assert status == 0, err
        for said in ('"answer_level": {"cell": 1.0, "fine": 0.5, "tests": [34, 48], "way": null}',
                     "a search for a way round over cells 1 wide, a finer one (0.5) near a box on another floor",
                     "g_scenario_loaded_structure:u16", "g_scenario->0x130:i32", "g_player_records->0x44->0x2c:unit",
                     "then, in another level, the level answer's"):
            assert said in o, (said, o)
        assert "the way file" not in o, o
        kept, bad = os.path.join(HERE, "ways", "level-way.txt"), os.path.join(stage.dir, "bad-way.txt")
        status, o, err = capture(stage.argv(*level_too, "--level-way", kept), stage.env())
        assert status == 0 and '"way": "level-way.txt"' in o and "the ways, holds, stand places and avoided places of the " \
            "way file level-way.txt first; a search for a way round" in o, err + o
        with open(bad, "w") as f:
            f.write("level 52\nway 7 1 2\n")
        for argv, want in ((device_too + ("--level-way", kept), "--level-way needs --answer-level"),
                           (level_too + ("--level-way", os.path.join(stage.dir, "no-such-way.txt")),
                            "--level-way: the way file cannot be read"),
                           (level_too + ("--level-way", bad), "--level-way: line 2 of bad-way.txt is no line"),
                           (device_too + ("--answer-level", "--scripts"), "--answer-level needs --answer-volume"),
                           (device_too + ("--answer-volume", "--answer-level"), "--answer-level needs --answer-volume"),
                           (dry + ("--answer-level",), "--answer-level needs --answer-view"),
                           (level_too + ("--level-tests", "x"), "--level-tests is a comma list")):
            status, o, err = capture(stage.argv(*argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        assert not os.path.exists(stage.seen), "something ran"


class StructureWorld(LevelWorld):
    """LevelWorld with the level's structure index and its table of structure changes: TABLE is [(volume, from, to)], NOW the
    index of the current structure. Once script 40's volume waits are passed it waits on the structure index (a sleep until
    function 13 of function 510 and WANTED) until the index is WANTED or more. The index changes to a row's other structure
    in the read that finds the unit inside the row's volume while the row's structure is the current one (not for a volume in
    DEAD); CHANGED lists the rows taken. With EARLY, script 44 waits on the index from the level's start. With FINISHED,
    script 40's thread stays in the list once the index is WANTED, its sleep -1; with LOOP, script 44 then waits for the
    index to be 0 again (a script that waits on it in a loop)."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, table=(), wanted=2, dead=(), early=False,
                 finished=False, loop=False, **world):
        LevelWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.table, self.wanted, self.now, self.changed = [tuple(r) for r in table], wanted, 0, []
        self.dead, self.early, self.finished, self.loop = set(dead), early, finished, loop

    def read(self):
        LevelWorld.read(self)
        for k, (vol, a, b) in enumerate(self.table):
            if a == self.now and vol not in self.dead and self.inside_box(vol):
                self.now = b
                self.changed.append((k, round(self.t, 1)))
                break

    def threads(self):
        got = LevelWorld.threads(self)
        wait = ("call", 13, None, [("call", 510, None, []), ("value", 5, self.wanted)])
        if self.now < self.wanted:
            if self.early:
                got.append((0x002c0004, 44, 13, wait, 0, [13, 21, 0]))
            if not self.waits:
                got.insert(0, (0x00280000, 40, 13, wait, 0, [13, 21, 0]))
        else:
            if self.finished:
                got.insert(0, (0x00280000, 40, None, None, -1, []))
            if self.loop:
                back = ("call", 13, None, [("call", 510, None, []), ("value", 5, 0)])
                got.append((0x002c0004, 44, 13, back, 0, [13, 21, 0]))
        return got


# volumes where the level goes from one structure to another (0 is where it begins), and the table's rows for them.
# The first, from 0 to 5, leads away and is the nearest
STRUCTURE_BOXES = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                   20: ((9.0, 6.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),
                   21: ((7.0, 8.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),
                   22: ((14.0, 9.0, 0.8), 20.0, (1.5, 1.5, 2.0), 0xffff),
                   23: ((1.0, 5.5, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}
STRUCTURE_TABLE = ((23, 0, 5), (20, 0, 1), (21, 1, 0), (22, 1, 2))


def structure_world_run(limit=700.0, boxes=STRUCTURE_BOXES, table=STRUCTURE_TABLE, **world):
    """level_world_run() with a StructureWorld: (the world, the level's answer)."""
    w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=StructureWorld, table=table, **world)
    return w, a.level


@check
def structure_waits():
    """The structure index a script waits for, from its thread's call, and the values read for the level's table of structure
    changes."""
    wanted = scripts_read.structure_wanted
    assert wanted(("call", 13, None, [("call", 510, None, []), ("value", 5, 2)])) == 2
    assert wanted(("call", 2, None, [("call", 13, None, [("value", 5, 3), ("call", 510, None, [])])])) == 3
    assert wanted(("call", 34, None, [("value", 5, 9), ("call", 500, None, [])])) is None
    specs, row = structures.structure_specs(), structures.STRUCTURE_ROWS
    assert specs == ["g_scenario_loaded_structure:u16", "g_scenario->0x130:i32", "g_game_allegiance_globals->0xc6:u16"], specs
    assert row % (structures.STRUCTURE_ROW * 3 + 4) == "g_scenario->0x134->0x2e:u16"
    assert not memory.watch_specs(specs + [row % 0x2e])[1]
    return "2 waits read and one that is none; 3 values and the rows"


@check
def level_structure():
    """--answer-level where the level changes its structure: once script 40's volume wait has passed it waits on the level's
    structure index at 2 or more. The answer reads the index (0) and the level's table of structure changes, takes the row of
    structure 0 that leads toward 2 (not the nearer row that leads away, nor the rows of another structure), walks into its
    volume, sees the index change, then takes the row from 1 to 2; the wait ends, and the report gives the table and each
    change."""
    w, lv = structure_world_run()
    s = lv.summary()
    assert [p[0] for p in w.passed] == [9] and [c[0] for c in w.changed] == [1, 3] and w.now == 2, (
        w.passed, w.changed, w.now, [r["what"] for r in lv.rows][-8:])
    hops = [(h["script"], h["index"], h.get("structure")) for h in lv.hops]
    assert hops == [(40, 9, None), (40, 20, [1, 0, 1]), (40, 22, [3, 1, 2])], hops
    ch, tb = s["structure changes"], s["structure tables"]
    assert [c["became"] for c in ch] == [1, 2] and all(c["done at"] is not None for c in ch) and ch[0]["wanted"] == 2, ch
    assert tb and tb[0]["now"] == 0 and tb[0]["rows"] == 4 and tb[0]["table"][1] == [20, 0, 1] and tb[0]["waiting"] == [40], tb
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    for words in ("The level's structure index read 0 at", "its table of structure changes: 4 rows",
                  "A structure change gone for from", "row 3, from 1 to 2 in volume 22; done at",
                  "Script 40's structure change in volume 20"):
        assert words in text, (words, text)
    assert any("the level's structure index went from 0 to 1: the change is done" in r["what"] for r in lv.rows)
    return "volume 9, then the rows from 0 to 1 and from 1 to 2 (done at %.0f and %.0f s)" % tuple(c["done at"] for c in ch)


@check
def level_structure_choices():
    """Which row of the structure table is gone for. One whose volume changes nothing is left alone after STRUCTURE_INSIDE
    seconds and the next one tried, though it leads away. A script that waits on the index from the level's start does not
    keep the answer from the volume waits. Without a table no structure change is stood or gone for."""
    w, lv = structure_world_run(dead=(20,))
    s = lv.summary()
    assert [c[0] for c in w.changed] == [0] and w.now == 5 and [40, 20] in s["left alone"] and \
        s["structure changes"][0]["left"] is not None and s["structure changes"][1]["became"] == 5, (
            w.changed, s["structure changes"], s["left alone"])
    assert any("the structure index still 0: this row is left alone" in r["what"] for r in lv.rows)
    w, lv = structure_world_run(early=True)
    first = lv.hops[0]
    assert (first["script"], first["index"]) == (40, 9) and [c[0] for c in w.changed] == [1, 3] and w.now == 2, (first, w.changed)
    w, lv = structure_world_run(limit=200.0, table=())
    assert [p[0] for p in w.passed] == [9] and not w.changed and not lv.summary()["structure changes"]
    return "a dead row left alone, the volumes before an early wait, and no table"


@check
def level_structure_back():
    """After a structure change script 40's thread stays in the list, finished, and another script waits for the index to be 0
    again: no stand for the finished thread, and the row back (volume 21, 2 to 0) is not gone for."""
    boxes = {9: STRUCTURE_BOXES[9], 20: STRUCTURE_BOXES[20], 21: ((5.0, 3.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}
    w, lv = structure_world_run(limit=500.0, boxes=boxes, table=((20, 0, 2), (21, 2, 0)), finished=True, loop=True)
    said = [r["what"] for r in lv.rows]
    assert [c[0] for c in w.changed] == [0] and w.now == 2, (w.changed, w.now, said[-8:])
    assert any("no stand: script 40's thread has finished" in x for x in said) and \
        not any(x.startswith("script 40 goes on") for x in said), said[-12:]
    assert any("row 1 (volume 21, 2 to 0) leads back to a structure the answer's own change left" in x for x in said), said[-12:]
    assert [(h["script"], h["index"]) for h in lv.hops] == [(40, 9), (40, 20)], lv.hops
    return "the finished thread and the row back both left alone"


class WaveWorld(StructureWorld):
    """StructureWorld with a script (46) that begins once the structure is WANTED: it waits for volume WAVE, then for the
    structure index to be 0 again (its waves over, the way back let open). The game time runs 30 ticks a second. For the
    first BEFORE seconds the level before is still read: its script 76 waits for volume WAVE, by its own later clock; script
    76 of this level sleeps from then on."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, wave=9, before=0.0, **world):
        StructureWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.wave, self.wave_since, self.wave_at, self.before = wave, None, None, before

    def game_time(self):
        return int(self.t * 30) + (90000 if self.t < self.before else 0)

    def read(self):
        StructureWorld.read(self)
        if self.now == self.wanted and self.wave_at is None:
            self.wave_since = (self.wave_since or self.t) if self.inside_box(self.wave) else None
            if self.wave_since is not None and self.t - self.wave_since >= 2.0:
                self.wave_at = self.t

    def threads(self):
        if self.t < self.before:
            return [(0x004c0009, 76, 34, ("call", 34, None, [("value", 5, self.wave), ("call", 500, None, [])]), 0,
                     [34, 21, 0])]
        got = StructureWorld.threads(self)
        if self.before:
            got.append((0x004c0001, 76, None, None, -2, []))
        if self.now == self.wanted:
            got.append((0x002e0006, 46, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 0)]), 0, [13, 21, 0])
                       if self.wave_at else
                       (0x002e0006, 46, 34, ("call", 34, None, [("value", 5, self.wave), ("call", 500, None, [])]), 0,
                        [34, 21, 0]))
        return got


class OutWorld(StandWorld):
    """StandWorld whose script 40 may wait until the player and a group are both OUT of a volume (a step ("out", volume) in
    WAITS): each test of the box under a not (function 25), an "and" (function 5) over the two. The group
    comes out of the box only while the player is out of it and within REACH of the door at DOOR, SECONDS in all (a door that
    opens for a unit beside it; REACH None: it comes out by itself). INSIDE counts the reads the player was in the box during
    that wait."""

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
        test = lambda who: ("call", 25, None, [("call", 33, None, [("value", 5, k), who])])
        return [(0x00280000, 40, 5, ("call", 5, None, [
            test(("call", 500, None, [])), test(("call", 28, None, []))]), 0, [5, 21, 0])]


def still_answer():
    """A level answer of no run, to ask by hand; it keeps no rows."""
    world = LevelWorld([0.0, 0.0, 1.6], OUT_BOXES, (15,))
    lv = answer_of(world)
    lv._row = lambda *args: None
    return lv


@check
def volumes_to_be_out_of():
    """The volumes a wait asks the player to be OUT of: those whose every test is negated."""
    def test(volume, function=33):
        return ("call", function, None, [("value", 5, volume), ("call", 500, None, [])])

    def call(function, *args):
        return ("call", function, None, list(args))
    both, either, no = 5, 6, scripts_read.LEVEL_NOT
    for expr, out in ((call(both, call(no, test(45)), call(no, test(45, 34))), [45]),
                      (call(both, call(no, test(45)), test(45, 34)), []), (test(9), []), (call(no, call(no, test(9))), []),
                      (call(no, call(either, test(9), test(8))), [8, 9]), (None, [])):
        assert scripts_read.volumes_out(expr) == out, (expr, out)


OUT = ("out", 25)
OUT_BOXES = {25: ((6.5, 1.5, 0.8), 0.0, (2.0, 1.6, 2.0), 0xffff), 15: ((8.0, -3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
OUT_WAY = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
    25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0], [4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]}}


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
    walked = s["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [OUT, 15] and w.inside == 0 and walked["ended"] == "walked to its end", (
        w.passed, w.inside, walked, said[-10:])
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "the player is to be out of it" in text and "standing out of volume 25" in text, text

    class NextWorld(OutWorld):
        """OutWorld whose script next waits for a machine that moves only for a unit at the way's end."""

        def read(self):
            if self.waits and self.waits[0] == "machine":
                VolumeWorld.read(self)
                if geometry.flat(self.unit(), (5.0, 0.0)) <= 0.6:
                    self.left_s = (self.seconds if self.left_s is None else self.left_s) - self.FRAME
                    if self.left_s <= 0:
                        self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            OutWorld.read(self)
    w2, lv2, said2 = out_run((OUT, "machine", 15), NextWorld, ways=OUT_WAY, seconds=8.0, reach=None)
    walked2 = lv2.summary()["way file"]["walked"][0]
    assert [p[0] for p in w2.passed] == [OUT, "machine", 15] and walked2["ended"] == "walked to its end" and \
        walked2["to"] > w2.passed[0][1], (w2.passed, walked2, said2[-10:])
    return "out of volume 25 by its way, the wait passed at %.0f s; passed while walked (%.0f s) and walked to the end " \
        "(%.0f s)" % (w.passed[0][1], w2.passed[0][1], walked2["to"])


@check
def level_out_no_way():
    """With no way the unit walks up to the box and stands outside, no farther off than OUT_NEAR; one that begins in it
    walks out."""
    w, _, said = out_run(seconds=60.0, reach=None)
    stood = [x.split(", ")[1] for x in said if "standing out of volume 25" in x]        # ["1.93 from its side"]
    assert [p[0] for p in w.passed] == [OUT, 15] and w.inside == 0 and len(stood) == 1 and \
        0 < float(stood[0].split()[0]) <= stands.OUT_NEAR, (w.passed, w.inside, said[-10:])
    w2, _, said2 = out_run(seconds=20.0, reach=None, start=[6.9, 1.6, 1.6])
    assert [p[0] for p in w2.passed] == [OUT, 15] and w2.inside > 0 and any("out of volume 25 (" in x for x in said2), (
        w2.passed, w2.inside)
    return "from inside, walked out in %d reads" % w2.inside


@check
def level_row_back():
    """The row of the structure table that leads back to a structure the answer left is let be while the scripts first seen
    since then wait at a volume, and gone for once they wait on the index themselves. A script of the level before, read at a
    volume's wait as that level ended, does not keep it shut."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 20: ((6.0, 3.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),
             21: ((3.0, 7.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff), 28: ((9.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    go = lambda **kw: level_world_run(limit=600.0, boxes=boxes, waits=(9,), kind=WaveWorld, wave=28,
                                      table=((20, 0, 2), (21, 2, 0)), finished=True, **kw)
    w, a = go()
    assert [c[0] for c in w.changed][:2] == [0, 1] and w.wave_at is not None and w.wave_at < w.changed[1][1], (
        w.changed, w.wave_at, [r["what"] for r in a.level.rows][-12:])
    w2, a2 = go(before=12.0)
    assert any(x["script"] == 76 for x in a2.level.waits) and [c[0] for c in w2.changed][:2] == [0, 1], (
        w2.changed, a2.level.volume_seen, [r["what"] for r in a2.level.rows][-12:])
    return "the row back at %.0f s, after the waves' wait at %.0f s" % (w.changed[1][1], w.wave_at)


@check
def level_row_back_from_save():
    """A run from a kept save has seen no change of its own: the row is one back until the script of the waves is done, unless
    the unit is by the places of the way file's way to its volume. A wait that the index answers already asks for no row."""
    def asked(index, row, wants=0):
        """The volumes gone for with the structure index at INDEX, a table of one ROW and a script that WANTS an index."""
        lv.structure_now, lv.structure_rows = lambda: index, lambda: [dict(zip(("row", "volume", "from", "to"), row))]
        waits_on = ("call", 13, None, [("call", 510, None, []), ("value", 5, wants)])
        return [x[1] for x in lv.structure_waits([(0x00830000, 387, 13, waits_on, 0, [13, 21, 0])], 900.0)]
    lv = still_answer()
    lv.resumed, lv.frame = True, ((0.0, 0.0, 0.0), 0.0)
    lv.ways = {"level": None, "file": "stand-in", "ways": {21: [[3.0, 5.0, 0.0], [3.0, 7.0, 0.0]]}}
    lv.volume_scripts, lv.volume_seen = {344: 10.0}, {344: 10.0}
    for waves, at, volumes in (("other", [30.0, 0.0, 0.5], []), ("other", [3.2, 5.1, 0.5], [21]),
                               ("structure", [30.0, 0.0, 0.5], [21])):
        lv.waiting_now, lv.unit_at = {344: waves}, at
        assert asked(2, (1, 21, 2, 0)) == volumes, (waves, at)
    lv.structures_left = {2: 10.0}
    assert asked(0, (2, 4, 0, 3)) == [] and asked(0, (2, 4, 0, 3), wants=3) == [4]


@check
def way_fall_joined():
    """A unit that falls off the side of a way that climbs goes on from the place behind at its height. A place ahead at that
    height further off than 2.0 and than the one behind (beyond a wall) changes nothing; a near one ahead is gone on from."""
    lv, pushes = still_answer(), []
    lv._push = lambda *args, **kw: pushes.append(kw.get("kept"))
    climb = [[0.0, 0.0, 1.0], [1.0, 0.0, 1.0], [2.0, 0.0, 1.5], [3.0, 0.0, 2.0], [4.0, 0.0, 2.5]]
    here = {"unit centre": [2.4, -0.9, 1.0], "point": [2.4, -0.9, 1.6], "direction": [1.0, 0.0, 0.0]}
    for more, at in (([], 1), ([[4.9, 1.0, 1.0]], 1), ([[3.4, -0.9, 1.0]], 5)):
        places = climb + more
        lv.kept = {"volume": 25, "places": places, "runs": [False] * len(places), "at": 4, "fails": 0, "backs": 0,
                   "note": {"reached": 4, "backs": 0, "pushes": 0, "places": len(places)}}
        assert lv.follow_way(None, None, 0.0, 500.0, here) and lv.kept["at"] == at and pushes.pop()[1] == at, (more, lv.kept)
        assert more or lv.kept["note"]["falls"] == 1, lv.kept


class NextWorld(BackWorld):
    """BackWorld whose fall of the game time is another level's start: the count of trigger volumes is COUNTS[0] before it
    and COUNTS[1] from EARLY seconds before the fall, and the script then waits on the volumes of THEN. With SCENE, the new
    level opens with a scene of that many seconds, at whose end the time falls once more; its first picture, for a second, is
    the player's own view, as in the game."""

    def __init__(self, start, boxes, waits, then, counts, early=0.0, scene=None, **world):
        BackWorld.__init__(self, start, boxes, waits, **world)
        self.then, self.counts, self.early, self.scene = then, counts, early, scene

    def read(self):
        at, self.first = self.back_at, list(self.then)
        BackWorld.read(self)
        if at is not None and not self.backs:
            self.count = self.counts[self.t >= at - self.early]
        elif at is not None and self.back_at is None:
            self.count = self.counts[1]
            if self.scene is not None and self.backs == 1:
                self.back_at = self.scene_end = at + self.scene

    def values(self):
        v = BackWorld.values(self)
        if self.scene_end - (self.scene or 0.0) <= self.t < self.scene_end - (self.scene or 0.0) + 1.0:
            v[0] = list(self.eye)
        return v


@check
def level_next():
    """--answer-level when a level ends and the next begins: the game time falls as at a set back, but the count of trigger
    volumes is another's. It is told as another level, not as a set back or a death, what was kept of the level before is
    forgotten (a run from a save is one no more, the structures left can be gone to), and the next level's waits are
    answered; also when the new count is read before the time's fall. A second fall soon after, no wait passed, is the end of
    the new level's opening scene; also for an answer that begins during that scene, or so soon that the first time it reads
    is the level's before. The same count is a set back."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    told = []
    for counts, early, scene, begins in (((52, 132), 0.0, None, 0.0), ((52, 132), 2.5, None, 0.0), ((52, 132), 0.0, 6.0, 0.0),
                                         ((52, 132), 0.0, 6.0, 72.0), ((52, 132), 2.5, 6.0, 69.0), ((52, 52), 0.0, None, 0.0)):
        w = NextWorld([0.0, 0.0, 1.6], boxes, (9, 9), (12,), counts, early, scene, scene_end=20.0, back_at=70.0)
        lv = answer_of(w)
        lv.resumed, lv.structures_left, lv.volume_scripts = not begins, {0: -1, 2: 5}, {41: -1}
        play(w, lv, 300.0, begins=begins, over=lambda: w.passed and w.passed[-1][0] == 12)
        q = lv.summary()
        assert w.passed and w.passed[-1][0] == 12, (counts, early, w.passed)
        text = "\n".join(player_report.level_text(dict(q, rows=lv.rows)))
        if counts[0] == counts[1]:
            assert len(q["set back"]) == 1 and not q["levels"] and lv.resumed and lv.structures_left == {0: -1, 2: 5}, q
            continue
        assert not q["set back"] and not lv.deaths, q["set back"]
        if begins:
            assert w.backs == 2 and not q["levels"] and "The level was set back at" not in text, (w.backs, q["levels"], text)
            continue
        assert [n["volumes"] for n in q["levels"]] == [[52, 132]], q["levels"]
        assert not lv.resumed and not lv.structures_left and 41 not in lv.volume_scripts and lv.back_rest is None
        assert "Another level began at" in text and "The level was set back at" not in text, text
        assert (scene is not None) == ("play began" in q["levels"][0]) == ("its opening scene over" in text), q["levels"]
        told.append("%.0f s" % q["levels"][0]["run second"])
    return "another level told at %s (the count read with the time's fall, before it, and with a scene first), its " \
        "volume answered" % ", ".join(told)


GOAL_BOXES = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 7: ((1.5, -1.0, 0.8), 0.0, (0.6, 0.6, 2.0), 0xffff),
              12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
FURTHER = ((3.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)       # a box of a volume that a check adds


def way_text(text, name="ways.txt"):
    """The way file TEXT as it is read. The temporary file is gone on return."""
    with scratch_folder() as d:
        path = os.path.join(d, name)
        with open(path, "w") as f:
            f.write(text)
        return way_files.read_ways(path)


def goal_run(goals, boxes=None, limit=200.0, **kw):
    """GOAL_BOXES and more BOXES with a way file of these GOALS and of the lines after them: the world, the level answer, the
    volumes gone for."""
    ways = way_text("level 30\nstart 0 0 1.6 0\ngoals %s\n" % goals)
    w, a = level_world_run(limit=limit, boxes={**GOAL_BOXES, **(boxes or {})}, ways=ways, **kw)
    return w, a.level, [h["index"] for h in a.level.summary()["hops"]]


@check
def way_goals_lines():
    """The "goals" lines of a way file, and those that are none."""
    for lines, goals in (("goals 9/20 12\ngoals 21\n", [[9, 20], [12], [21]]), ("goals 9 s1 12\n", [[9], ["s1"], [12]]),
                         ("goals 9 s1/3 12\n", [[9], ["s1/3"], [12]]), ("way 9  1 1 0\n", [])):
        got = way_text("start 0 0 0 0\n" + lines)["goals"]
        assert got == goals, (lines, got)
    for bad in ("goals\n", "goals 9/ 12\n", "goals a\n", "goals s1/ 12\n"):
        try:
            way_text(bad, "bad.txt")
        except ValueError as e:
            assert "line 1 of bad.txt" in str(e), e
        else:
            raise AssertionError("read: %r" % bad)


@check
def level_goals():
    """Without goals the answer goes for the nearest of the volumes the scripts wait for, and stands at one that never passes;
    with them only for the goals' own, by their order, any one volume of a group, and on to the next as soon as its script
    asks."""
    boxes, waits = {20: FURTHER}, dict(also=(42, 7))        # (the nearer wait, script 42's, never passes)
    w, lv, went = goal_run("9/20 12", boxes, **waits)
    assert [k for k, _ in w.passed] == [9, 12] and went == [9, 12], (w.passed, went)
    w2, a2 = level_world_run(limit=200.0, boxes=GOAL_BOXES, ways=dict(lv.ways, goals=[]), **waits)
    went2 = [h["index"] for h in a2.level.summary()["hops"]]
    assert not w2.passed and went2 == [7], (w2.passed, went2)
    return "9 then 12 at %.0f and %.0f s past a nearer wait that never passes" % (w.passed[0][1], w.passed[1][1])


@check
def level_way_of_each():
    """Of two way files the one that names the level's count of trigger volumes is used, with its own start frame, and keeps
    its place among them when it is read again; one whose level is not there stays unused. Two for one level are refused."""
    texts = {"first.txt": "level 52\nstart 5 5 5 90\nway 9  1 1 0\n", "second.txt": "level 30\nstart 0 0 1.6 0\ngoals 9 12\n"}
    with scratch_folder() as d:
        paths = [os.path.join(d, name) for name in texts]
        for path, text in zip(paths, texts.values()):
            with open(path, "w") as f:
                f.write(text)
        first, second = [way_files.read_ways(path) for path in paths]
        _, a = level_world_run(limit=60.0, boxes=GOAL_BOXES, also=(42, 7), ways=[first, second])
        lv = a.level
        assert lv.ways == second and lv.ways_off is None and lv.frame[0] == [0.0, 0.0, 1.6] and lv.frame[1] == 0.0
        assert any("the way file second.txt is used from here on" in r["what"] for r in lv.rows), lv.rows[:4]
        os.utime(paths[1], ns=(1, 1))
        lv.reread_ways(200.0)
        assert len(lv.rereads) == 1 and lv.ways["goals"] == second["goals"] and lv.ways_all[1] is lv.ways and \
            lv.ways_all[0] == first, lv.rereads
        _, a = level_world_run(limit=60.0, boxes=GOAL_BOXES, also=(42, 7), ways=[first])
        assert a.level.ways_off and a.level.goals() == [] and a.level.summary()["hops"][0]["index"] == 7
        with Stage() as stage:
            base = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device", "--answer-volume",
                    "--scripts", "2", "--answer-level", "--level-way", paths[0], "--level-way")
            status, out, err = capture(stage.argv(*base, paths[1]), stage.env())
            assert status == 0, err
            settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
            assert settings["answer_level"]["way"] == "first.txt, second.txt", settings
            status, out, err = capture(stage.argv(*base, paths[0]), stage.env())
            assert status != 0 and "no two the same" in err, err


@check
def level_goals_structure():
    """A structure among the goals is gone for between the volumes, by the level's own table, or by the volume that the goal
    names where two bring that structure. Only the goal naming a volume stays done after a later goal."""
    run = lambda goals, table: goal_run(goals, {3: FURTHER}, 300.0, waits=(9, 12), kind=StructureWorld, table=table)
    w, _, went = run("9 s1 12", ((7, 0, 5), (3, 0, 1)))
    assert went == [9, 3, 12] and w.now == 1, (went, w.now)
    for goals, by in (("9 s1/3 12", 3), ("9 s1 12", 7)):
        _, lv, went = run(goals, ((7, 0, 1), (3, 0, 1)))
        lv.structure_now = lambda: 0
        assert went == [9, by, 12] and (lv.goal_change([]) is None) == (by == 3), (goals, went, lv.goal_change([]))


@check
def level_goal_too_early():
    """While the next goal is asked for but too early yet there is no stand for the script that goes on, nor for another's
    volume, and a later goal, asked for meanwhile, is not gone for before it. A goal between, asked for by no script, is done
    once the unit stands in its box; elsewhere it is waited for."""
    class LongStand(StandWorld):
        def __init__(self, start, boxes, waits, scene_end, also, **kw):
            StandWorld.__init__(self, start, boxes, waits, 170.0, 99.0, scene_end=scene_end, also=also, **kw)
    long = dict(waits=(9, "machine", 15), also=(42, 12), kind=LongStand)
    w, lv, went = goal_run("9 12\nafter 12  global 3 not 0  most 60", {15: GOAL_BOXES[7]}, 180.0, **long)
    note, stood = lv.earlies[0], [(s["from"], s["to"]) for s in lv.stands]
    assert went == [9, 12] and note["volume"] == 12 and 60.0 <= note["to"] - note["from"] <= 65.0 and \
        lv.hops[1]["read at"] <= note["to"] + 5.0 and all(b is not None and b - f < 10.0 for f, b in stood), (
            w.passed, note, stood, lv.hops)
    _, _, went = goal_run("9 12 15\nafter 12  global 3 not 0  most 90", {15: FURTHER}, 260.0, waits=(9, 15), also=(42, 12))
    assert went[:2] == [9, 12], went
    for x, inside in ((2.0, True), (12.0, False)):
        _, lv, went = goal_run("9 13 12", {15: GOAL_BOXES[7], 13: ((x, 1.0, 0.3), 0.0, (3.0, 3.0, 3.0), 0xffff)}, 120.0, **long)
        said = any("stands in volume 13, and no script asks for it" in r["what"] for r in lv.rows)
        assert went == ([9, 12] if inside else [9]) and said == inside, (x, went, [r["what"] for r in lv.rows][-6:])
    return "gone for %.0f s after it was asked for" % (note["to"] - note["from"])


@check
def level_saved_wait():
    """A wait the game's save has passed already. A run begun (or set back) past volume 9's wait, its script waiting for the
    end of a squad that only comes once the unit is at the end of the way on (an "onward" line): the volume whose box holds
    the unit counts as passed, the way on is walked, and the squad's end and the next volume follow. Outside that box,
    without the line, or with a script waiting for the volume, nothing is counted."""
    class BehindWorld(SquadWorld):
        """The squad behind a door: none of its units is there until the player's unit has been at the way's end."""

        def __init__(self, start, boxes, waits, **world):
            SquadWorld.__init__(self, start, boxes, waits, **world)
            self.waits, self.opened, self.behind = [12], None, None
            self.eye[:2] = at

        def read(self):
            if self.opened is None:
                self.behind = self.behind or self.foe
                self.foe = [60.0, 60.0, 1.0]
                if geometry.flat(self.unit(), (0.5, 4.5)) <= 0.8:
                    self.opened, self.foe = self.t, self.behind
            SquadWorld.read(self)

    def go(place, rules={9: (25, 20.0)}):
        at[:] = place
        return fire_world_run(watcher=FightWatcher, kind=BehindWorld, foe_until=1e9, fight=True, foe=(0.0, 7.5, 1.0),
                              foe_shield=0.0, shield=0.0, limit=260.0, ways={
                                  "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {},
                                  "avoid": {}, "onwards": rules, "ways": {25: [[3.0, 2.5, 0.0], [2.0, 3.5, 0.0],
                                                                  [0.5, 4.5, 0.0]]}})
    at = [3.0, 2.0]
    w, lv = go([3.0, 2.0])
    told = [r for r in lv.rows if "the save had passed that wait" in r["what"]]
    assert len(told) == 1 and "in volume 9's box" in told[0]["what"] and w.opened is not None and \
        w.foe_gone is not None and [p[0] for p in w.passed] == [12] and lv.summary()["stands"][0]["onward"] == 25, (
            told, w.opened, w.foe_gone, w.passed, [r["what"] for r in lv.rows][-12:])
    for place, rules in (([0.0, 0.0], {9: (25, 20.0)}), ([3.0, 2.0], {})):
        w2, lv2 = go(place, rules)
        assert w2.opened is None and not w2.passed and not [r for r in lv2.rows if "had passed" in r["what"]], (
            place, rules, w2.opened, w2.passed)
    return "counted at %.0f s, the way on walked, the squad there from %.0f s and gone at %.0f s, volume 12 at %.0f s" % (
        told[0]["run second"], w.opened, w.foe_gone, w.passed[0][1])


class LateWorld(LevelWorld):
    """A LevelWorld whose script global 3 is set at 110 s."""
    script_globals = {3: lambda t: 1 if t >= 110.0 else 0}


AFTER_BOXES = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((0.5, -1.5, 0.8), 0.0, (0.4, 0.4, 2.0), 0xffff),
               15: ((3.0, -2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}


def after_run(limit=200.0, most=300.0, kind=LateWorld, **more):
    """A level whose scripts wait for volume 9 and, in vain, for 12, which is nearer, by a way file whose "after" line has 12
    too early until global 3 is set, MOST seconds at most (None: no way file): the world, the level answer, its summary."""
    ways = None if most is None else {
        "level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {},
        "afters": {12: {"tests": [(3, "not", 0)], "most": most}}, **more}
    w, a = level_world_run(limit=limit, boxes=AFTER_BOXES, waits=(9,), kind=kind, ways=ways, also=(42, 12))
    return w, a.level, a.level.summary()


@check
def level_after():
    """A way file's line "after V  global ..": the wait for V is not gone for until the level's globals read so, however near
    its box is; every other wait is meanwhile (a hold would stop them), and it is gone for once its most seconds are over.
    Without the line the nearer wait is gone for first."""
    w, lv, s = after_run()
    early, hops = s["way file"]["too early"], s["hops"]
    assert [h["index"] for h in hops] == [9, 12] and w.passed and w.passed[0][1] < 100.0 and \
        hops[1]["read at"] >= 109.0 and len(early) == 1 and early[0]["volume"] == 12 and \
        109.0 <= early[0]["to"] <= 116.0 and early[0]["why"] == "its globals read as asked", (w.passed, early, hops)
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "Script 42's wait for volume 12 too early (global 3 not 0; 300 s at most)" in text, text
    over = after_run(most=50.0)[2]["way file"]["too early"][0]
    assert over["to"] - over["from"] >= 50.0 and over["to"] < 105.0 and "waited" in over["why"], over
    assert after_run(most=None)[2]["hops"][0]["index"] == 12
    return "volume 9 first, volume 12 (nearer) from %.0f s on, its global set at 110 s; at most 50 s: from %.0f s" % (
        hops[1]["read at"], over["to"])


@check
def level_after_look():
    """Until then the view rests on the place of a "look" line, if there is one."""
    turned = {}
    for looks in (True, False):
        class RestWorld(LateWorld):
            script_globals = {3: lambda t: 0}
            seen = turned.setdefault(looks, [])

            def read(self):
                if self.t >= 70.0:
                    self.seen.append(abs(geometry.off(self.yaw, geometry.bearing(self.unit(), (-3.0, -4.0)))))
                LateWorld.read(self)
        after_run(130.0, kind=RestWorld, start=(0.0, 0.0, 0.0, 0.0), looks={12: [-3.0, -4.0, 0.0]} if looks else {})
    assert max(turned[True]) <= common.LEVEL_FIGHT_AIM + 2.0 and max(turned[False]) > 60.0, {
        looks: (min(v), max(v)) for looks, v in turned.items()}


@check
def level_after_structure():
    """A row of the structure table that comes after the volume waits is not gone for when its way leads by the wait that is
    only too early, and is when that way lies behind the unit."""
    to_12, to_15 = [[3.0, 2.0, 0.0], [1.5, 0.0, 0.0], [0.5, -1.5, 0.0]], [[1.5, -1.8, 0.0], [3.0, -2.0, 0.0]]
    with put_back():
        level.LevelAnswer.structure_waits = lambda self, threads, second: [
            (387, 15, {"row": 1, "volume": 15, "from": 2, "to": 0, "away": 0, "wanted": 0}, False)]
        by_it = after_run(140.0, ways={12: to_12, 15: to_15})[2]["hops"]
        behind = after_run(140.0, ways={12: to_12[:1] + [[3.1, 2.1, 0.0]], 15: to_12[:1] + to_15})[2]["hops"]
    assert [h["index"] for h in by_it][:2] == [9, 12] and by_it[1]["read at"] >= 109.0, by_it
    assert behind[0]["index"] == 15 and behind[0]["read at"] < 30.0, behind


@check
def level_after_again():
    """A volume passed since the last set back is too early for no other script, nor after a set back to a tick later than its
    pass; it is again after one to a tick before that. For a run from a save that has passed no wait it is while the unit
    stands by the volume's own way, not once it is by a way that leads on from there."""
    lv = still_answer()
    lv.ways = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {},
               "ways": {12: [[1.0, 0.0, 0.0], [3.0, 2.0, 0.0]], 25: [[3.5, 2.5, 0.0], [6.0, 5.0, 0.0]]},
               "afters": {12: {"tests": [(3, "not", 0)], "most": 50.0}}}
    lv.watch_value, lv.frame = lambda spec: 0, ((0.0, 0.0, 0.0), 0.0)
    lv.passed = [(40, 12)]
    assert not lv.too_early(43, 12, 250.0) and not lv.early
    lv.passed = [(40, 9)]
    assert lv.too_early(43, 12, 250.0) and (43, 12) in lv.early
    for back, early in ((4000, False), (2000, True)):
        lv.passed, lv.went, lv.early, lv.time_high = [(40, 12)], {12: 3000}, {}, 5000
        lv.set_back(None, None, 250.0, 250.0, back)
        lv.passed = [(40, 9)]
        assert lv.too_early(43, 12, 250.0) is early and lv.went == ({} if early else {12: 3000}), (back, lv.went)
    lv.resumed, lv.passed = True, []
    for place, early in (([1.5, 0.5, 0.0], True), ([5.5, 4.6, 0.0], False), ([20.0, 20.0, 0.0], True)):
        lv.unit_at, lv.early = place, {}
        assert lv.too_early(43, 12, 250.0) == early, place
    lv.time_high, note = 100, {"to": None, "why": None}
    lv.early = {(42, 12): note}
    lv.set_back(None, None, 300.0, 300.0, 10)
    assert not lv.early and note["why"] == "the level was set back", (lv.early, note)


def back_run(back_at, limit=400.0, late=0.0):
    """A level set back at the second BACK_AT: the world, the level answer, its summary."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    w = BackWorld([0.0, 0.0, 1.6], boxes, (9, 12), 20.0, None, back_at=back_at, late=late)
    lv = answer_of(w)
    play(w, lv, limit)
    return w, lv, lv.summary()


@check
def level_set_back():
    """--answer-level when the level is set back: the game time read with the script threads falls over 50 ticks (a revert
    to a checkpoint), the script waits again for a volume already passed, and the answer forgets its passed waits and answers
    them again; the report says so. A game time that only runs on sets nothing back. A unit found in a box by a read from
    before the set back, and then at the start, was moved by it and not carried, and the walk goes on."""
    w, lv, s = back_run(70.0)
    back, went = s["set back"], [h["index"] for h in s["hops"]]
    assert w.backs == 1 and [p[0] for p in w.passed] == [9, 9, 12], w.passed
    assert len(back) == 1 and back[0]["passed"] == 1 and back[0]["game time"][1] < back[0]["game time"][0] - 50, back
    assert s["passed"] == [[40, 9], [40, 12]] and went[:1] == [9] and went[-2:] == [9, 12], (s["passed"], went)
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "The level was set back at" in text and "its waits read again" in text, text
    assert any("the level was set back; the 1 waits passed" in r["what"] for r in lv.rows), lv.rows
    w2, _, s2 = back_run(None, 200.0)
    assert not s2["set back"] and [p[0] for p in w2.passed] == [9, 12], w2.passed
    w3, lv3, _ = back_run(41.0, 300.0, late=8.0)
    said = [r["what"] for r in lv3.rows]
    assert w3.backs == 1 and [p[0] for p in w3.passed] == [9, 12] and not any("carried out" in x for x in said) and any(
        "the set back moved the unit, the walk begins again" in x for x in said), (w3.passed, said[-12:])
    return "set back once at %.0f s with 1 wait passed: volumes 9 and 12 answered again (%s)" % (
        back[0]["run second"], ", ".join("%.0f s" % p[1] for p in w.passed))


@check
def level_pace_learnt():
    """The free walk's size: one that carried the unit across a set back is not learnt from. One faster walk is none yet, two
    are, and they are forgotten RATE_KEPT walks later. A set back has it learnt again, not from the jump back itself."""
    lv = still_answer()
    for moved in (0.50, 0.52, 0.48, 0.50, 0.51):
        assert lv.learn_rate(moved, 2)
    near = lambda rate: abs(lv.rate_best - rate) < 0.001
    assert near(0.255) and not lv.learn_rate(5.17, 7) and near(0.255), lv.rate_best
    assert lv.learn_rate(0.9, 2) and near(0.26), lv.rate_best
    assert lv.learn_rate(0.88, 2) and near(0.44), lv.rate_best
    for _ in range(steering.RATE_KEPT):
        assert lv.learn_rate(0.5, 2)
    assert near(0.25), lv.rate_best
    lv.time_high = 4000
    lv.set_back(None, None, 0.0, 500.0, 3200)
    assert lv.rate_best == 0.0 and lv.rate_walks == 0 and len(lv.backs) == 1, (lv.rate_best, lv.backs)
    assert not lv.learn_rate(45.0, 12) and lv.rate_best == 0.0 and lv.learn_rate(0.5, 2) and near(0.25), lv.rate_best


@check
def level_rest_grows():
    """Set backs in a row to the same save stand longer each time, up to a most. One to a save made after a structure change
    keeps that change, one before it forgets it."""
    lv = still_answer()

    def back(second, to):
        """How often in a row, and how long, the unit stands after a set back at SECOND to the game time TO."""
        lv.time_high = 6000
        lv.set_back(None, None, 0.0, second, to)
        return lv.back_rest["of"], lv.back_rest["until"] - lv.back_rest["from"]
    assert back(500.0, 3200) == (1, level.BACK_REST), lv.back_rest
    lv.structures_left, lv.volume_scripts = {0: 1000, 2: 5000}, {41: 900, 44: 4000}
    assert back(600.0, 3205) == (2, 2 * level.BACK_REST), lv.back_rest
    assert lv.structures_left == {0: 1000} and lv.volume_scripts == {41: 900}, (lv.structures_left, lv.volume_scripts)
    for k in range(20):
        rested = back(700.0 + 50.0 * k, 3205)
    assert rested[1] == level.BACK_REST_MOST and back(2000.0, 4500)[0] == 1, (rested, lv.back_rest)


@check
def level_endless():
    """A wait whose condition can only give false (a script's look-out that goes round for ever) is no wait to go for,
    however near its volume; the others are answered, and the report tells of it."""
    call = lambda n, *a: ("call", n, None, list(a))
    yes, no = ("value", scripts_read.LEVEL_BOOLEAN, 0xffffff01), ("value", scripts_read.LEVEL_BOOLEAN, 0xffffff00)
    inside = call(33, ("value", 7, 20), call(28))
    out = call(21, call(0, call(2, inside, call(571, yes), call(571, no)), no), ("value", 7, 60))
    for expr, want in ((out, True), (call(21, call(0, no, inside), ("value", 7, 15)), False), (call(21, inside), False),
                       (call(21, call(5, inside, no)), True), (call(21, call(6, inside, no)), False), (call(0, no), False),
                       (call(21, no), True), (call(21), False), (("global", 41), False), (None, False), (("...",), False)):
        assert scripts_read.never_ends(expr) == want, (expr, want)

    class LookOut(LevelWorld):
        reads_of_threads = 0

        def threads(self):
            self.reads_of_threads += 1
            # (one read in five finds the thread inside what it waits for)
            frame = (33, inside, 0, [33, 2, 0, 21, 0]) if self.reads_of_threads % 5 == 0 else (21, out, 5, [21, 0])
            return [(0x00770003, 77, frame[0], frame[1], frame[2], frame[3])] + LevelWorld.threads(self)
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff),
             20: ((0.5, 0.0, 0.8), 0.0, (4.0, 4.0, 4.0), 0xffff)}
    w, a = level_world_run(kind=LookOut, boxes=boxes)
    s = a.level.summary()
    assert [p[0] for p in w.passed] == [9, 12] and [h["index"] for h in s["hops"]] == [9, 12] and \
        s["endless"] == {"77": [20]}, (w.passed, s["hops"], s["endless"])
    text = "\n".join(player_report.level_text(dict(s, rows=a.level.rows)))
    assert "script 77's wait on volume 20 never passes" in text, text
    return "11 conditions told apart; volume 20 beside the start left out, 9 and 12 passed at %.0f and %.0f s" % (
        w.passed[0][1], w.passed[1][1])
