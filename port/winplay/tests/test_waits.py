"""port/winplay/tests/test_waits.py: which wait the unit goes for next, how long it stands, and what a set back or the next
level changes."""

import json
import os

from winplay import geometry, memory, player_report
from winplay.player import (
    common, device, level, scripts_read, stands, steering, structures, view, volume, waits, way_files)
from winplay.tests.support import HERE, capture, change, check, put_back, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.worlds import DEVICE_COLS, DeviceWorld, VOLUME_COLS, VolumeWorld
from winplay.tests.level_worlds import (
    BackScripts, BackWorld, LevelScripts, LevelWatcher, LevelWorld, StandWorld, level_world_run)
from winplay.tests.fight_worlds import FightWatcher, SquadWorld, fire_world_run


def stand_world_run(limit=400.0, waits=(9, "machine", 15), also=(42, 12), **world):
    """level_world_run's view, device, volume and level answers against a StandWorld: (world, answer)."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((1.0, 4.5, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             15: ((7.0, 3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    w = StandWorld([0.0, 0.0, 1.6], boxes, waits, also=also, **world)
    w.yaw = 0.0
    d = device.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", 0.0
    v = volume.VolumeAnswer(dict(VOLUME_COLS))
    v.state = "another level"
    lv = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, LevelScripts(w, 2.0), LevelWatcher(w))
    a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.volume, a.level = v, lv
    a.phase, a.next_at = "device", 1e9
    a.frame_time = DeviceWorld.FRAME
    samples, next_read = [], 0.0
    while w.t < limit:
        w.read()
        if w.t >= next_read:
            samples.append((w.t, w.values()))
            next_read = round(w.t + 0.5, 3)
        a.poll(w, w.t, w.t, samples)
    return w, a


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
    test of function 34 on a constant volume, inside the innermost frame's expression of a thread with a sleep until among
    its frames; a thread sleeping in a block whose later statements test volumes is no wait); the answer waits out the
    opening scene (the camera far from the player's unit), takes the nearest of the waited volumes (a far one waits all the
    while), reads its box once through the watcher, walks straight into it and stands there until no thread tests it, then
    answers the next wait the same way; a volume on an object or one the level lacks is left alone; no wait, no push; a fault
    of its own ends it, not the run; the watches, the settings and the refusals."""
    import math
    w, a = level_world_run(boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                                  12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff),
                                  14: ((40.0, 40.0, 0.8), 0.0, (2.0, 2.0, 2.0), 0xffff)}, also=(42, 14))
    lv = a.level.summary()
    assert [p[0] for p in w.passed] == [9, 12], (w.passed, lv["hops"], a.level.rows[-8:])
    hops = lv["hops"]
    assert [(h["script"], h["index"]) for h in hops][:2] == [(40, 9), (40, 12)] and \
        all(h["passed at"] is not None and h["inside at"] is not None for h in hops[:2]), hops
    assert [42, 14, 56.57] in lv["distances"] and [40, 9, 3.61] in lv["distances"], lv["distances"]
    assert hops[0]["view at"] >= 20.0 and hops[0]["read at"] >= 20.0, hops[0]
    first_push = min(r["run second"] for r in a.level.rows if r.get("moved") is not None or
                     r.get("turned") is not None)
    assert first_push >= 20.0, "a push before the player's view: %r" % first_push
    assert lv["passed"] == [[40, 9], [40, 12]], lv
    waits = dict(((x["script"], tuple(x["volumes"])), x) for x in lv["waits"])
    assert sorted(waits) == [(40, (9,)), (40, (12,)), (42, (14,))] and \
        "(function 34)[0x9, ? (function 500)]" in waits[(40, (9,))]["expression"], lv["waits"]
    text = "\n".join(player_report.level_text(dict(lv, rows=a.level.rows)))
    assert "Script 40's wait for volume 9" in text and "passed at" in text and "script 40, function 2 (volume 9)" \
        in text, text
    # the nearest the unit came to each box's middle: within the box for the two passed; a wait never got into gives it in
    # the report
    assert all(h["nearest"] is not None and h["nearest"] <= 1.0 for h in hops[:2]), hops
    blocked = dict(hops[0], **{"inside at": None, "passed at": None, "nearest": 4.21})
    assert "never inside (the unit's centre 4.21 from its middle at the nearest); not passed" in \
        "\n".join(player_report.level_text(dict(lv, hops=[blocked]))), blocked
    walks = lv["walks"]
    # a box on an object and one the level lacks: left alone, no push
    w2, a2 = level_world_run(limit=120.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 7)}, waits=(9, 33))
    l2 = a2.level.summary()
    assert l2["left alone"] == [[40, 9]] and not l2["hops"] and l2["walks"] == 0, l2
    w3, a3 = level_world_run(limit=120.0, waits=(33,))
    l3 = a3.level.summary()
    assert l3["left alone"] == [[40, 33]] and l3["walks"] == 0, l3
    # no wait at all: no push
    w4, a4 = level_world_run(limit=120.0, waits=())
    l4 = a4.level.summary()
    assert l4["walks"] == 0 and l4["turns"] == 0 and not l4["hops"] and l4["state at the end"] == "reading", l4
    # a fault of its own ends it, not the run
    w5b = LevelWorld([0.0, 0.0, 1.6], {}, (9,))

    def broken(*args):
        raise RuntimeError("a made-up fault")
    d = device.DeviceAnswer(dict(DEVICE_COLS))
    d.state = "done"
    v = volume.VolumeAnswer(dict(VOLUME_COLS))
    v.state = "another level"
    lv5 = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, LevelScripts(w5b), LevelWatcher(w5b))
    lv5.read = broken
    a6 = view.ViewAnswer(0.0, camera=(0, 1), device=d)
    a6.volume, a6.level, a6.phase, a6.frame_time = v, lv5, "device", DeviceWorld.FRAME
    w5b.read()
    a6.poll(w5b, 1.0, 1.0, [(1.0, w5b.values())])
    assert lv5.problem and "made-up fault" in lv5.problem, lv5.problem
    # the option: its watches and settings, and its refusals
    with Stage() as stage:
        base = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device")
        status, o, err = capture(stage.argv(*(base + ("--answer-volume", "--scripts", "--answer-level",
                                                      "--level-tests", "34,0x30"))), stage.env())
        assert status == 0 and '"answer_level": {"cell": 1.0, "fine": 0.5, "tests": [34, 48], "way": null}' in o and \
            "a search for a way round over cells 1 wide, a finer one (0.5) near a box on another floor" in o and \
            "g_scenario_loaded_structure:u16" in o and "g_scenario->0x130:i32" in o and "the way file" not in o and \
            "g_player_records->0x44->0x2c:unit" in o and "then, in another level, the level answer's" in o, err + o
        # --level-way: the kept file named in the settings; refused without the level
        # answer, for a file that is not there and for one with a line that is none of a way file's
        third = base + ("--answer-volume", "--scripts", "--answer-level")
        kept = os.path.join(HERE, "ways", "level-way.txt")
        status, o, err = capture(stage.argv(*(third + ("--level-way", kept))), stage.env())
        assert status == 0 and '"way": "level-way.txt"' in o and \
            "the ways, holds, stand places and avoided places of the way file level-way.txt first; a search for a way round" in o, \
            err + o
        bad = os.path.join(stage.dir, "bad-way.txt")
        with open(bad, "w") as f:
            f.write("level 52\nway 7 1 2\n")
        for argv, want in (((base + ("--level-way", kept)), "--level-way needs --answer-level"),
                           ((third + ("--level-way", os.path.join(stage.dir, "no-such-way.txt"))),
                            "--level-way: the way file cannot be read"),
                           ((third + ("--level-way", bad)), "--level-way: line 2 of bad-way.txt is no line")):
            status, o, err = capture(stage.argv(*argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        for argv, want in (((base + ("--answer-level", "--scripts")), "--answer-level needs --answer-volume"),
                           ((base + ("--answer-volume", "--answer-level")), "--answer-level needs --answer-volume"),
                           (("--dry-run", "--no-data", "--answer-level"), "--answer-level needs --answer-view"),
                           ((base + ("--answer-volume", "--scripts", "--answer-level", "--level-tests", "x")),
                            "--level-tests is a comma list")):
            status, o, err = capture(stage.argv(*argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        assert not os.path.exists(stage.seen), "something ran"
    return "two waits passed in turn (at %s s), %d walks; a box on an object, a missing one, no wait, a fault" % (
        " and ".join("%.0f" % p[1] for p in w.passed), walks)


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


@check
def level_structure():
    """--answer-level where the level changes its structure: once script 40's volume wait has passed it waits on the level's
    structure index at 2 or more. The answer reads the index (0) and the level's table of structure changes, takes the row of
    structure 0 that leads toward 2 (not the nearer row that leads away, nor the rows of another structure), walks into its
    volume, sees the index change, then takes the row from 1 to 2; the wait ends, and the report gives the table and each
    change. A row whose volume changes nothing is left alone after STRUCTURE_INSIDE seconds and the next row tried. A script
    that waits on the index from the level's start does not keep the answer from the volume waits. Without a table the answer goes on to the volume waits."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             20: ((9.0, 6.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),      # 0 -> 1
             21: ((7.0, 8.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),      # 1 -> 0 (back)
             22: ((14.0, 9.0, 0.8), 20.0, (1.5, 1.5, 2.0), 0xffff),    # 1 -> 2
             23: ((1.0, 5.5, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}      # 0 -> 5 (away), the nearest
    table = ((23, 0, 5), (20, 0, 1), (21, 1, 0), (22, 1, 2))
    assert scripts_read.structure_wanted(("call", 13, None, [("call", 510, None, []), ("value", 5, 2)])) == 2 and \
        scripts_read.structure_wanted(("call", 2, None, [("call", 13, None, [("value", 5, 3), ("call", 510, None, [])])])) \
        == 3 and scripts_read.structure_wanted(("call", 34, None, [("value", 5, 9), ("call", 500, None, [])])) is None
    assert structures.structure_specs() == ["g_scenario_loaded_structure:u16", "g_scenario->0x130:i32", "g_game_allegiance_globals->0xc6:u16"] and \
        structures.STRUCTURE_ROWS % (structures.STRUCTURE_ROW * 3 + 4) == "g_scenario->0x134->0x2e:u16"
    assert not memory.watch_specs(structures.structure_specs() + [structures.STRUCTURE_ROWS % 0x2e])[1]
    w, a = level_world_run(limit=700.0, boxes=boxes, waits=(9,), kind=StructureWorld, table=table)
    lv = a.level
    s = lv.summary()
    assert [p[0] for p in w.passed] == [9] and [c[0] for c in w.changed] == [1, 3] and w.now == 2, (
        w.passed, w.changed, w.now, [r["what"] for r in lv.rows][-8:])
    hops = [(h["script"], h["index"], h.get("structure")) for h in lv.hops]
    assert hops == [(40, 9, None), (40, 20, [1, 0, 1]), (40, 22, [3, 1, 2])], hops
    ch = s["structure changes"]
    assert len(ch) == 2 and [c["became"] for c in ch] == [1, 2] and all(c["done at"] is not None for c in ch) and \
        ch[0]["wanted"] == 2, ch
    tb = s["structure tables"]
    assert tb and tb[0]["now"] == 0 and tb[0]["rows"] == 4 and tb[0]["table"][1] == [20, 0, 1] and \
        tb[0]["waiting"] == [40], tb
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "The level's structure index read 0 at" in text and "its table of structure changes: 4 rows" in text and \
        "A structure change gone for from" in text and "row 3, from 1 to 2 in volume 22; done at" in text and \
        "Script 40's structure change in volume 20" in text, text
    assert any("the level's structure index went from 0 to 1: the change is done" in r["what"] for r in lv.rows)
    done = [c["done at"] for c in ch]
    # a row whose volume changes nothing: left alone, the other row of the structure next (it leads away, and is taken all
    # the same)
    w2, a2 = level_world_run(limit=700.0, boxes=boxes, waits=(9,), kind=StructureWorld, table=table, dead=(20,))
    s2 = a2.level.summary()
    assert [c[0] for c in w2.changed] == [0] and w2.now == 5 and [40, 20] in s2["left alone"] and \
        s2["structure changes"][0]["left"] is not None and s2["structure changes"][1]["became"] == 5, (
            w2.changed, s2["structure changes"], s2["left alone"])
    assert any("the structure index still 0: this row is left alone" in r["what"] for r in a2.level.rows)
    # a script that waits on the index from the level's start: the volume wait first, then the changes
    w3, a3 = level_world_run(limit=700.0, boxes=boxes, waits=(9,), kind=StructureWorld, table=table, early=True)
    hops3 = [(h["script"], h["index"]) for h in a3.level.hops]
    assert hops3[0] == (40, 9) and [c[0] for c in w3.changed] == [1, 3] and w3.now == 2, (hops3, w3.changed)
    # no table (the index not read): no stand and nothing gone for
    w4, a4 = level_world_run(limit=200.0, boxes=boxes, waits=(9,), kind=StructureWorld, table=())
    assert [p[0] for p in w4.passed] == [9] and not w4.changed and not a4.level.summary()["structure changes"]
    # After the change script 40's thread stays, finished, and another script waits for the index to be 0 again: no stand for
    # the finished thread, and the row back (volume 21, 2 to 0) not gone for
    back = {9: boxes[9], 20: boxes[20], 21: ((5.0, 3.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff)}
    w5, a5 = level_world_run(limit=500.0, boxes=back, waits=(9,), kind=StructureWorld,
                             table=((20, 0, 2), (21, 2, 0)), finished=True, loop=True)
    what5 = [r["what"] for r in a5.level.rows]
    assert [c[0] for c in w5.changed] == [0] and w5.now == 2, (w5.changed, w5.now, what5[-8:])
    assert any("no stand: script 40's thread has finished" in x for x in what5) and \
        not any(x.startswith("script 40 goes on") for x in what5), what5[-12:]
    assert any("row 1 (volume 21, 2 to 0) leads back to a structure the answer's own change left" in x
               for x in what5), what5[-12:]
    assert [(h["script"], h["index"]) for h in a5.level.hops] == [(40, 9), (40, 20)], a5.level.hops
    return "volume 9, then the rows from 0 to 1 and from 1 to 2 (done at %s s); a dead row left alone; an early " \
        "wait; no table; a finished thread and a row back left alone" % " and ".join("%.0f" % d for d in done)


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
    WAITS: the script 341): each test of the box under a not (function 25), an "and" (function 5) over the two. The group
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


@check
def level_out():
    """A wait that asks the player to be OUT of a volume (every test of it under a not). The answer walks the way file's way,
    which ends beside the box, to its end and stands there until the group has come out too, never in the box; a way whose
    wait passes while it is walked is walked on to its end; with no way it stands no nearer than LEVEL_OUT_NEAR; a unit that
    begins in the box walks out of it. The row of the structure table that leads back to a structure the answer left is gone
    for once the scripts first seen at a volume's wait since then wait on the index themselves. A unit that falls off a way's
    heights goes on from the way's nearest place at its height."""
    def tst(v, f=33):
        return ("call", f, None, [("value", 5, v), ("call", 500, None, [])])

    def call(f, *args):
        return ("call", f, None, list(args))
    n = scripts_read.LEVEL_NOT
    assert scripts_read.volumes_out(call(5, call(n, tst(45)), call(n, tst(45, 34)))) == [45] and \
        scripts_read.volumes_out(call(5, call(n, tst(45)), tst(45, 34))) == [] and scripts_read.volumes_out(tst(9)) == [] and \
        scripts_read.volumes_out(call(n, call(n, tst(9)))) == [] and scripts_read.volumes_out(call(n, call(6, tst(9), tst(8)))) == [8, 9] \
        and scripts_read.volumes_out(None) == []
    boxes = {25: ((6.5, 1.5, 0.8), 0.0, (2.0, 1.6, 2.0), 0xffff), 15: ((8.0, -3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0], [4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]}}
    out = ("out", 25)
    w, a = level_world_run(limit=300.0, boxes=boxes, waits=(out, 15), kind=OutWorld, ways=way, seconds=20.0)
    s = a.level.summary()
    n1 = s["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [out, 15] and w.inside == 0 and n1["ended"] == "walked to its end", (
        w.passed, w.inside, n1, [r["what"] for r in a.level.rows][-10:])
    text = "\n".join(player_report.level_text(dict(s, rows=a.level.rows)))
    assert "the player is to be out of it" in text and "standing out of volume 25" in text, text
    # the wait passes while the way is walked: the way is walked to its end all the same, and what comes next (a machine that
    # moves only for a unit at the way's end) happens
    class NextWorld(OutWorld):
        def read(self):
            if self.waits and self.waits[0] == "machine":
                VolumeWorld.read(self)
                if geometry.flat(self.unit(), (5.0, 0.0)) <= 0.6:
                    self.left_s = (self.seconds if self.left_s is None else self.left_s) - self.FRAME
                    if self.left_s <= 0:
                        self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            OutWorld.read(self)
    w2, a2 = level_world_run(limit=300.0, boxes=boxes, waits=(out, "machine", 15), kind=NextWorld, ways=way,
                             seconds=8.0, reach=None)
    n2 = a2.level.summary()["way file"]["walked"][0]
    assert [p[0] for p in w2.passed] == [out, "machine", 15] and n2["ended"] == "walked to its end" and \
        n2["to"] > w2.passed[0][1], (w2.passed, n2, [r["what"] for r in a2.level.rows][-10:])
    # no way: no nearer the box than LEVEL_OUT_NEAR (a push's step less)
    w3, a3 = level_world_run(limit=300.0, boxes=boxes, waits=(out, 15), kind=OutWorld, seconds=60.0, reach=None)
    assert [p[0] for p in w3.passed] == [out, 15] and w3.inside == 0 and a3.level.out_since is None or \
        w3.passed, w3.passed
    st3 = [r["what"] for r in a3.level.rows if "standing out of volume 25" in r["what"]]
    assert len(st3) == 1 and [p[0] for p in w3.passed] == [out, 15] and w3.inside == 0, (st3, w3.passed, w3.inside)
    # a unit in the box walks out of it
    w4, a4 = level_world_run(limit=300.0, boxes=boxes, waits=(out, 15), kind=OutWorld, seconds=20.0, reach=None,
                             start=[6.9, 1.6, 1.6])
    assert [p[0] for p in w4.passed] == [out, 15] and w4.inside > 0 and \
        any("out of volume 25 (" in r["what"] for r in a4.level.rows), (w4.passed, w4.inside)
    # the row back: left alone while the new script waits for its volume, gone for once it waits on the index
    b5 = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 20: ((6.0, 3.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff),
          21: ((3.0, 7.0, 0.8), 0.0, (1.5, 1.5, 2.0), 0xffff), 28: ((9.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    w5, a5 = level_world_run(limit=600.0, boxes=b5, waits=(9,), kind=WaveWorld, wave=28,
                             table=((20, 0, 2), (21, 2, 0)), finished=True)
    assert [c[0] for c in w5.changed][:2] == [0, 1] and w5.wave_at is not None and \
        w5.wave_at < w5.changed[1][1], (w5.changed, w5.wave_at, [r["what"] for r in a5.level.rows][-12:])
    assert any("leads back to a structure" in r["what"] and r["run second"] < w5.wave_at + 5.0
               for r in a5.level.rows) or w5.wave_at, a5.level.rows
    # a script of the level before, read at a volume's wait as that level ended, does not keep the row back shut
    w6, a6 = level_world_run(limit=600.0, boxes=b5, waits=(9,), kind=WaveWorld, wave=28, before=12.0,
                             table=((20, 0, 2), (21, 2, 0)), finished=True)
    assert any(x["script"] == 76 for x in a6.level.waits) and [c[0] for c in w6.changed][:2] == [0, 1], (
        w6.changed, a6.level.volume_seen, [r["what"] for r in a6.level.rows][-12:])
    # off the side of a way that climbs: again from the place behind at the unit's height
    lv = a5.level
    places = [[0.0, 0.0, 1.0], [1.0, 0.0, 1.0], [2.0, 0.0, 1.5], [3.0, 0.0, 2.0], [4.0, 0.0, 2.5]]
    pushes = []
    lv._push = lambda *args, **kw: pushes.append(kw.get("kept"))
    lv.kept = {"volume": 25, "places": places, "runs": [False] * len(places), "at": 4, "fails": 0, "backs": 0,
               "note": {"reached": 4, "backs": 0, "pushes": 0, "places": 5}}
    here = {"unit centre": [2.4, -0.9, 1.0], "point": [2.4, -0.9, 1.6], "direction": [1.0, 0.0, 0.0]}
    assert lv.follow_way(None, None, 0.0, 500.0, here) and lv.kept["at"] == 1 and lv.kept["note"]["falls"] == 1 and \
        pushes and pushes[0][1] == 1, (lv.kept, pushes)
    # with a place ahead at that height too, but further than 2.0 and than the one behind (beyond a wall):
    # still the one behind; a near one ahead is gone on from
    for far, at in (([4.9, 1.0, 1.0], 1), ([3.4, -0.9, 1.0], 5)):
        lv.kept = {"volume": 25, "places": places + [far], "runs": [False] * 6, "at": 4, "fails": 0, "backs": 0,
                   "note": {"reached": 4, "backs": 0, "pushes": 0, "places": 6}}
        assert lv.follow_way(None, None, 0.0, 500.0, here) and lv.kept["at"] == at, (far, lv.kept)
    # a run from a kept save has seen no change of its own: the row is one back until the script of the waves is done, unless
    # the unit is by the places of the way file's way to its volume
    lv = a6.level
    lv.resumed, lv.structures_left, lv.go_on = True, {}, set()
    lv.structure_now, lv.structure_rows = lambda: 2, lambda: [{"row": 1, "volume": 21, "from": 2, "to": 0}]
    lv.ways, lv.ways_off, lv.frame = {"level": None, "file": "stand-in", "ways": {
        21: [[3.0, 5.0, 0.0], [3.0, 7.0, 0.0]]}}, None, ((0.0, 0.0, 0.0), 0.0)
    lv.volume_scripts, lv.volume_seen = {344: 10.0}, {344: 10.0}
    asked = [(0x00830000, 387, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 0)]), 0, [13, 21, 0])]
    got = []
    for state, place in (("other", [30.0, 0.0, 0.5]), ("other", [3.2, 5.1, 0.5]), ("structure", [30.0, 0.0, 0.5])):
        lv.waiting_now, lv.unit_at = {344: state}, place
        got.append([x[1] for x in lv.structure_waits(asked, 900.0)])
    # and a wait that the index answers already asks for no row
    lv.structure_now, lv.structure_rows = lambda: 0, lambda: [{"row": 2, "volume": 4, "from": 0, "to": 3}]
    lv.structures_left = {2: 10.0}
    got.append(lv.structure_waits(asked, 901.0))
    more = [(0x00830000, 387, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 3)]), 0, [13, 21, 0])]
    got.append([x[1] for x in lv.structure_waits(more, 902.0)])
    assert got == [[], [21], [21], [], [4]], got
    return "out of volume 25 by its way, the wait passed at %.0f s; passed while walked (%.0f s) and walked to the end " \
        "(%.0f s); no way: stood off; from inside, walked out in %d reads; the row back at %.0f s, after the waves' " \
        "wait at %.0f s; a fall joined again" % (w.passed[0][1], w2.passed[0][1], n2["to"], w4.inside,
                                                  w5.changed[1][1], w5.wave_at)


class NextWorld(BackWorld):
    """BackWorld whose fall of the game time is another level's start: the count of trigger volumes is COUNTS[0] before it
    and COUNTS[1] from EARLY seconds before the fall, and the script then waits on the volumes of THEN. With SCENE, the time
    falls once more that many seconds later (the new level's opening scene is over)."""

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
                self.back_at = at + self.scene


@check
def level_next():
    """--answer-level when a level ends and the next begins: the game time falls as at a set back, but the count of trigger
    volumes is another's. It is told as another level, not as a set back or a death, what was kept of the level before is
    forgotten (a run from a save is one no more, the structures left can be gone to), and the next level's waits are
    answered; also when the new count is read before the time's fall. A second fall soon after, no wait passed, is the end of
    the new level's opening scene. The same count is a set back."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    told = []
    for counts, early, scene in (((52, 132), 0.0, None), ((52, 132), 2.5, None), ((52, 132), 0.0, 6.0),
                                 ((52, 52), 0.0, None)):
        w = NextWorld([0.0, 0.0, 1.6], boxes, (9, 9), (12,), counts, early, scene, scene_end=20.0, back_at=70.0)
        w.yaw = 0.0
        d = device.DeviceAnswer(dict(DEVICE_COLS))
        d.state, d.set_at = "done", 0.0
        v = volume.VolumeAnswer(dict(VOLUME_COLS))
        v.state = "another level"
        lv = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), LevelWatcher(w))
        lv.resumed, lv.structures_left, lv.volume_scripts = True, {0: -1, 2: 5}, {41: -1}
        a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
        a.volume, a.level, a.phase, a.next_at, a.frame_time = v, lv, "device", 1e9, DeviceWorld.FRAME
        samples, next_read = [], 0.0
        while w.t < 300.0 and not (w.passed and w.passed[-1][0] == 12):
            w.read()
            if w.t >= next_read:
                samples.append((w.t, w.values()))
                next_read = round(w.t + 0.5, 3)
            a.poll(w, w.t, w.t, samples)
        q = lv.summary()
        assert w.passed and w.passed[-1][0] == 12, (counts, early, w.passed)
        text = "\n".join(player_report.level_text(dict(q, rows=lv.rows)))
        if counts[0] == counts[1]:
            assert len(q["set back"]) == 1 and not q["levels"] and lv.resumed and lv.structures_left == {0: -1, 2: 5}, q
            continue
        assert not q["set back"] and not lv.deaths and [n["volumes"] for n in q["levels"]] == [[52, 132]], (
            q["set back"], q["levels"])
        assert not lv.resumed and not lv.structures_left and 41 not in lv.volume_scripts and lv.back_rest is None
        assert "Another level began at" in text and "The level was set back at" not in text, text
        assert (scene is not None) == ("play began" in q["levels"][0]) == ("its opening scene over" in text), q["levels"]
        told.append("%.0f s" % q["levels"][0]["run second"])
    return "another level told at %s (the count read with the time's fall, before it, and with a scene first), its " \
        "volume answered" % ", ".join(told)


@check
def level_goals():
    """A way file's "goals" lines, and a way file for each level.
     Without goals the answer goes for the nearest of the volumes the
    scripts wait for, and stands at one that never passes; with them only
    for the goals' own, by their order, any one volume of a group, and on to
    the next as soon as its script asks. Of two files the one that names the
    level's count of trigger volumes is used, with its own start frame; one
    whose level is not there stays unused. A line of goals that is none is
    refused, and so are two files for one level."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 7: ((1.5, -1.0, 0.8), 0.0, (0.6, 0.6, 2.0), 0xffff),
             12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    with scratch_folder() as d:
        def way(name, text):
            with open(os.path.join(d, name), "w") as f:
                f.write(text)
            return way_files.read_ways(os.path.join(d, name))
        first = way("first.txt", "level 52\nstart 5 5 5 90\nway 9  1 1 0\n")
        second = way("second.txt", "level 30\nstart 0 0 1.6 0\ngoals 9/20 12\ngoals 21\n")
        assert second["goals"] == [[9, 20], [12], [21]] and first["goals"] == [], second["goals"]
        for bad in ("goals\n", "goals 9/ 12\n", "goals a\n", "goals s1/ 12\n"):
            try:
                way("bad.txt", bad)
            except ValueError as e:
                assert "line 1 of bad.txt" in str(e), e
            else:
                raise AssertionError("read: %r" % bad)
        # the nearer wait of script 42 never passes: without goals it is all the answer goes for
        w0, a0 = level_world_run(limit=200.0, boxes=boxes, also=(42, 7), ways=dict(second, goals=[]))
        assert not w0.passed and [h["index"] for h in a0.level.summary()["hops"]] == [7], a0.level.summary()["hops"]
        w, a = level_world_run(limit=200.0, boxes=boxes, also=(42, 7), ways=[first, second])
        lv = a.level
        assert [k for k, _ in w.passed] == [9, 12] and [h["index"] for h in lv.summary()["hops"]] == [9, 12], (
            w.passed, lv.summary()["hops"])
        assert lv.ways == second and lv.ways_off is None and lv.frame[0] == [0.0, 0.0, 1.6] and lv.frame[1] == 0.0
        rows = [r["what"] for r in lv.rows]
        assert any("the way file second.txt is used from here on" in r for r in rows), rows[:4]
        # the way file read again keeps its place among the others
        os.utime(second["path"], ns=(1, 1))
        lv.reread_ways(200.0)
        assert len(lv.rereads) == 1 and lv.ways["goals"] == second["goals"] and lv.ways_all[1] is lv.ways and \
            lv.ways_all[0] == first, lv.rereads
        # a structure among the goals: gone for between the volumes, by the level's own table
        third = way("third.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 s1 12\n")
        assert third["goals"] == [[9], ["s1"], [12]], third["goals"]
        w3, a3 = level_world_run(limit=300.0, boxes={**boxes, 3: ((3.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)},
                                 waits=(9, 12), kind=StructureWorld, table=((7, 0, 5), (3, 0, 1)), ways=third)
        assert [h["index"] for h in a3.level.summary()["hops"]] == [9, 3, 12] and w3.now == 1, (
            a3.level.summary()["hops"], w3.now)
        # by the volume it names, where two bring that structure; not gone for again once a later goal is done
        named = way("named.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 s1/3 12\n")
        assert named["goals"] == [[9], ["s1/3"], [12]], named["goals"]
        for ways, by in ((named, 3), (third, 7)):
            w7, a7 = level_world_run(limit=300.0, boxes={**boxes, 3: ((3.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)},
                                     waits=(9, 12), kind=StructureWorld, table=((7, 0, 1), (3, 0, 1)), ways=ways)
            assert [h["index"] for h in a7.level.summary()["hops"]] == [9, by, 12], a7.level.summary()["hops"]
            a7.level.structure_now = lambda: 0
            assert (a7.level.goal_change([]) is None) == (by == 3), a7.level.goal_change([])
        # the next goal asked for but too early yet: no stand for the script that goes on, nor for another's volume
        class LongStand(StandWorld):
            def __init__(self, start, boxes, waits, scene_end, also, **kw):
                StandWorld.__init__(self, start, boxes, waits, 170.0, 99.0, scene_end=scene_end, also=also, **kw)
        early = way("early.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 12\nafter 12  global 3 not 0  most 60\n")
        w4, a4 = level_world_run(limit=180.0, boxes=dict(boxes) | {15: boxes[7]}, waits=(9, "machine", 15), also=(42, 12),
                                 kind=LongStand, ways=early)
        stood = [(s["from"], s["to"]) for s in a4.level.stands]
        note = a4.level.earlies[0]
        assert [h["index"] for h in a4.level.summary()["hops"]] == [9, 12] and note["volume"] == 12 and \
            60.0 <= note["to"] - note["from"] <= 65.0 and a4.level.hops[1]["read at"] <= note["to"] + 5.0 and \
            all(b is not None and b - f < 10.0 for f, b in stood), (w4.passed, note, stood, a4.level.hops)
        # A goal between, asked for by no script, is done once the unit stands in its box; elsewhere it is waited for
        over = way("over.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 13 12\n")
        for box, went in ((((2.0, 1.0, 0.3), 0.0, (3.0, 3.0, 3.0), 0xffff), [9, 12]),
                          (((12.0, 1.0, 0.3), 0.0, (3.0, 3.0, 3.0), 0xffff), [9])):
            w6, a6 = level_world_run(limit=120.0, boxes=dict(boxes) | {15: boxes[7], 13: box}, waits=(9, "machine", 15),
                                     also=(42, 12), kind=LongStand, ways=over)
            assert [h["index"] for h in a6.level.summary()["hops"]] == went and any(
                "stands in volume 13, and no script asks for it" in r["what"] for r in a6.level.rows) == (len(went) == 2), (
                    a6.level.hops, [r["what"] for r in a6.level.rows][-6:])
        # nor is a later goal, asked for meanwhile, gone for before it
        early = way("early.txt", "level 30\nstart 0 0 1.6 0\ngoals 9 12 15\nafter 12  global 3 not 0  most 90\n")
        _, a5 = level_world_run(limit=260.0, boxes={**boxes, 15: ((3.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)},
                                waits=(9, 15), also=(42, 12), ways=early)
        assert [h["index"] for h in a5.level.summary()["hops"]][:2] == [9, 12], a5.level.summary()["hops"]
        # no file of this level: as one of another level before
        w2, a2 = level_world_run(limit=60.0, boxes=boxes, also=(42, 7), ways=[first])
        assert a2.level.ways_off and a2.level.goals() == [] and a2.level.summary()["hops"][0]["index"] == 7
        with Stage() as stage:
            base = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device", "--answer-volume",
                    "--scripts", "2", "--answer-level", "--level-way", first["path"], "--level-way")
            status, out, err = capture(stage.argv(*(base + (second["path"],))), stage.env())
            settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0]) if status == 0 else None
            assert status == 0 and settings["answer_level"]["way"] == "first.txt, second.txt", out + err
            status, out, err = capture(stage.argv(*(base + (first["path"],))), stage.env())
            assert status != 0 and "no two the same" in err, err
    return "9 then 12 at %.0f and %.0f s past a nearer wait that never passes; the file of the level's count of two" % (
        w.passed[0][1], w.passed[1][1])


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


@check
def level_after():
    """A way file's line "after V  global ..": the wait for V is not gone for until the level's globals read so, however near
    its box is; every other wait is meanwhile (a hold would stop them), and with none left the unit stands, whatever row of
    the structure table a script asks for; it is gone for once its most seconds are over, and looked at anew after a set
    back. Meanwhile the view rests on the place of a "look" line, if there is one."""
    class LateWorld(LevelWorld):
        script_globals = {3: lambda t: 1 if t >= 110.0 else 0}
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((0.5, -1.5, 0.8), 0.0, (0.4, 0.4, 2.0), 0xffff)}
    way = lambda most: {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {},
                        "afters": {12: {"tests": [(3, "not", 0)], "most": most}}}
    w, a = level_world_run(limit=200.0, boxes=boxes, waits=(9,), kind=LateWorld, ways=way(300.0), also=(42, 12))
    s = a.level.summary()
    early, hops = s["way file"]["too early"], s["hops"]
    assert [h["index"] for h in hops] == [9, 12] and w.passed and w.passed[0][1] < 100.0 and \
        hops[1]["read at"] >= 109.0 and len(early) == 1 and early[0]["volume"] == 12 and \
        109.0 <= early[0]["to"] <= 116.0 and early[0]["why"] == "its globals read as asked", (w.passed, early, hops)
    text = "\n".join(player_report.level_text(dict(s, rows=a.level.rows)))
    assert "Script 42's wait for volume 12 too early (global 3 not 0; 300 s at most)" in text, text
    w2, a2 = level_world_run(limit=200.0, boxes=boxes, waits=(9,), kind=LateWorld, ways=way(50.0), also=(42, 12))
    e2 = a2.level.summary()["way file"]["too early"]
    assert e2[0]["to"] - e2[0]["from"] >= 50.0 and e2[0]["to"] < 105.0 and "waited" in e2[0]["why"], e2
    # With a "look" line the view rests on its place meanwhile
    yaws = {}
    for name, looks in (("rests", {12: [-3.0, -4.0, 0.0]}), ("round", {})):
        class LookWorld(LateWorld):
            script_globals = {3: lambda t: 0}
            seen = yaws.setdefault(name, [])

            def read(self):
                if self.t >= 70.0:
                    self.seen.append(abs(geometry.off(self.yaw, geometry.bearing(self.unit(), (-3.0, -4.0)))))
                LateWorld.read(self)
        level_world_run(limit=130.0, boxes=boxes, waits=(9,), kind=LookWorld, also=(42, 12),
                        ways=dict(way(300.0), looks=looks, start=(0.0, 0.0, 0.0, 0.0)))
    assert max(yaws["rests"]) <= common.LEVEL_FIGHT_AIM + 2.0 and max(yaws["round"]) > 60.0, {
        k: (min(v), max(v)) for k, v in yaws.items()}
    # without the line the nearer wait is gone for first
    w3, a3 = level_world_run(limit=200.0, boxes=boxes, waits=(9,), kind=LateWorld, also=(42, 12))
    assert a3.level.hops[0]["index"] == 12, a3.level.hops
    # a structure row that comes after the volume waits is not gone for when its way leads by the wait that is only too
    # early, and is when that way lies behind the unit
    boxes[15] = ((3.0, -2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)
    lines = {12: [[3.0, 2.0, 0.0], [1.5, 0.0, 0.0], [0.5, -1.5, 0.0]], 15: [[1.5, -1.8, 0.0], [3.0, -2.0, 0.0]]}
    with put_back():
        level.LevelAnswer.structure_waits = lambda self, threads, second: [
            (387, 15, {"row": 1, "volume": 15, "from": 2, "to": 0, "away": 0, "wanted": 0}, False)]
        w4, a4 = level_world_run(limit=140.0, boxes=boxes, waits=(9,), kind=LateWorld, ways=dict(
            way(300.0), ways=lines), also=(42, 12))
        w5, a5 = level_world_run(limit=140.0, boxes=boxes, waits=(9,), kind=LateWorld, ways=dict(
            way(300.0), ways={12: lines[12][:1] + [[3.1, 2.1, 0.0]], 15: [[3.0, 2.0, 0.0]] + lines[15]}),
            also=(42, 12))
    order4 = [h["index"] for h in a4.level.hops]
    assert order4[:2] == [9, 12] and a4.level.hops[1]["read at"] >= 109.0, a4.level.hops
    assert a5.level.hops[0]["index"] == 15 and a5.level.hops[0]["read at"] < 30.0, a5.level.hops
    lv = a2.level
    # a volume passed since the last set back is early for no other script
    lv.early, lv.passed, keep = {}, [(40, 12)], lv.watch_value
    lv.watch_value = lambda spec: 0
    assert not lv.too_early(43, 12, 250.0) and not lv.early
    lv.passed = [(40, 9)]
    assert lv.too_early(43, 12, 250.0) and (43, 12) in lv.early
    # nor after a set back to a tick later than its pass; early again after one to a tick before it
    for back, early in ((4000, False), (2000, True)):
        lv.passed, lv.went, lv.early, lv.time_high = [(40, 12)], {12: 3000}, {}, 5000
        lv.set_back(a2, w2, 250.0, 250.0, back)
        lv.passed = [(40, 9)]
        assert lv.too_early(43, 12, 250.0) is early and lv.went == ({} if early else {12: 3000}), (back, lv.went)
    # a run from a save that has passed no wait: early while it stands by the volume's own way, not once it is by a
    # way that leads on from there
    ways, lv.ways = lv.ways, dict(lv.ways, ways={12: [[1.0, 0.0, 0.0], [3.0, 2.0, 0.0]], 25: [[3.5, 2.5, 0.0],
                                                                                          [6.0, 5.0, 0.0]]})
    resumed, lv.resumed, lv.early, lv.passed, was = lv.resumed, True, {}, [], lv.unit_at
    for place, want in (([1.5, 0.5, 0.0], True), ([5.5, 4.6, 0.0], False), ([20.0, 20.0, 0.0], True)):
        lv.unit_at, lv.early = geometry.frame_to_world(lv.frame, place), {}
        assert lv.too_early(43, 12, 250.0) == want, (place, want)
    lv.ways, lv.resumed, lv.unit_at, lv.watch_value = ways, resumed, was, keep
    lv.time_high = 100
    lv.early, lv.push = {(42, 12): {"to": None, "why": None}}, None
    note = lv.early[(42, 12)]
    lv.set_back(a2, None, 300.0, 300.0, 10)
    assert not lv.early and note["why"] == "the level was set back", (lv.early, note)
    return "volume 9 first, volume 12 (nearer) from %.0f s on, its global set at 110 s; at most 50 s: from %.0f s" % (
        hops[1]["read at"], e2[0]["to"])


@check
def level_set_back():
    """--answer-level when the level is set back: the game time read with the script threads falls 50 ticks or more (a revert
    to a checkpoint), the script waits again for a volume already passed, and the answer forgets its passed waits and answers
    them again; the report says so. A game time that only runs on sets nothing back."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}

    def go(back_at, limit=400.0, late=0.0):
        w = BackWorld([0.0, 0.0, 1.6], boxes, (9, 12), 20.0, None, back_at=back_at, late=late)
        w.yaw = 0.0
        d = device.DeviceAnswer(dict(DEVICE_COLS))
        d.state, d.set_at = "done", 0.0
        v = volume.VolumeAnswer(dict(VOLUME_COLS))
        v.state = "another level"
        lv = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), LevelWatcher(w))
        a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
        a.volume, a.level, a.phase, a.next_at, a.frame_time = v, lv, "device", 1e9, DeviceWorld.FRAME
        samples, next_read = [], 0.0
        while w.t < limit:
            w.read()
            if w.t >= next_read:
                samples.append((w.t, w.values()))
                next_read = round(w.t + 0.5, 3)
            a.poll(w, w.t, w.t, samples)
        return w, lv
    w, lv = go(70.0)
    s = lv.summary()
    # volume 9 passed before the set back, then 9 and 12 again after it
    assert w.backs == 1 and [p[0] for p in w.passed] == [9, 9, 12], w.passed
    assert len(s["set back"]) == 1 and s["set back"][0]["passed"] == 1 and \
        s["set back"][0]["game time"][1] < s["set back"][0]["game time"][0] - 50, s["set back"]
    assert s["passed"] == [[40, 9], [40, 12]] and [h["index"] for h in s["hops"]][:1] == [9] and \
        [h["index"] for h in s["hops"]][-2:] == [9, 12], s["hops"]
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "The level was set back at" in text and "its waits read again" in text, text
    assert any("the level was set back; the 1 waits passed" in r["what"] for r in lv.rows), lv.rows
    w2, lv2 = go(None, 200.0)
    assert not lv2.summary()["set back"] and [p[0] for p in w2.passed] == [9, 12], w2.passed
    # a set back while the unit is inside the first box, the reads of its place 8 s behind: found inside by an old read, then
    # at the start, the unit was moved by the set back and not carried, and the walk goes on
    w4, lv4 = go(41.0, 300.0, late=8.0)
    assert w4.backs == 1 and [p[0] for p in w4.passed] == [9, 12], w4.passed
    assert any("the set back moved the unit, the walk begins again" in r["what"] for r in lv4.rows) and \
        not any("carried out" in r["what"] for r in lv4.rows), [r["what"] for r in lv4.rows][-12:]
    # the free walk's size: a walk that carried the unit across a set back is not learnt from, and a set back has it learnt
    # again
    lv3 = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w2, 2.0), LevelWatcher(w2))
    for moved in (0.50, 0.52, 0.48, 0.50, 0.51):
        assert lv3.learn_rate(moved, 2)
    assert abs(lv3.rate_best - 0.255) < 0.001, lv3.rate_best
    assert not lv3.learn_rate(5.17, 7) and abs(lv3.rate_best - 0.255) < 0.001, lv3.rate_best
    # one faster walk is none yet, two are; and they are forgotten 12 walks later
    assert lv3.learn_rate(0.9, 2) and abs(lv3.rate_best - 0.26) < 0.001, lv3.rate_best
    assert lv3.learn_rate(0.88, 2) and abs(lv3.rate_best - 0.44) < 0.001, lv3.rate_best
    for _ in range(steering.RATE_KEPT):
        assert lv3.learn_rate(0.5, 2)
    assert abs(lv3.rate_best - 0.25) < 0.001, lv3.rate_best
    lv3.time_high = 4000
    lv3.set_back(None, None, 0.0, 500.0, 3200)
    assert lv3.rate_best == 0.0 and lv3.rate_walks == 0 and len(lv3.backs) == 1, (lv3.rate_best, lv3.backs)
    # (nor from the jump back itself, when that is the first walk after it)
    assert not lv3.learn_rate(45.0, 12) and lv3.rate_best == 0.0 and lv3.learn_rate(0.5, 2) and \
        abs(lv3.rate_best - 0.25) < 0.001, lv3.rate_best
    # A set back to a save made after a structure change keeps it, one before it forgets it; and set backs in a row to the
    # same save stand longer each time, up to a most
    assert lv3.back_rest["of"] == 1 and lv3.back_rest["until"] == 500.0 + level.BACK_REST, lv3.back_rest
    lv3.structures_left, lv3.volume_scripts = {0: 1000, 2: 5000}, {41: 900, 44: 4000}
    lv3.time_high = 6000
    lv3.set_back(None, None, 0.0, 600.0, 3205)
    assert lv3.structures_left == {0: 1000} and lv3.volume_scripts == {41: 900} and lv3.back_rest["of"] == 2 and \
        lv3.back_rest["until"] == 600.0 + 2 * level.BACK_REST, (lv3.structures_left, lv3.back_rest)
    for k in range(20):
        lv3.time_high = 6000
        lv3.set_back(None, None, 0.0, 700.0 + 50.0 * k, 3205)
    assert lv3.back_rest["until"] - lv3.back_rest["from"] == level.BACK_REST_MOST, lv3.back_rest
    lv3.time_high = 6000
    lv3.set_back(None, None, 0.0, 2000.0, 4500)
    assert lv3.back_rest["of"] == 1, lv3.back_rest
    return "set back once at %.0f s with 1 wait passed: volumes 9 and 12 answered again (%s)" % (
        s["set back"][0]["run second"], ", ".join("%.0f s" % p[1] for p in w.passed))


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
