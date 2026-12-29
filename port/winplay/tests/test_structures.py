"""Test how the player gets a level to load the structure that a script waits for.

A structure is a part of the level, known by its index. Each row of the level's table of structure changes names a
trigger volume, the current structure and the one the game loads when the player enters that volume.
Start with level_structure. level_structure_choices covers which row the player goes for, and level_structure_back
and level_row_back the rows that lead back."""

from winplay import memory
from winplay.player import scripts_read, structures
from winplay.player.common import VOLUME_NONE
from winplay.player.scripts_read import LEVEL_BOOLEAN
from winplay.player.structures import LEVEL_EQUAL
from winplay.tests.support import check
from winplay.tests.worlds import (
    CURRENT_STRUCTURE, DEFAULT_BOXES, IF, TICKS_PER_SECOND, VOLUME_HAS_ALL,
    level_report_text, script_call, script_volume_test, structure_comparison)
from winplay.tests.level_worlds import StructureWorld, level_world_run, still_answer, waiting_thread


# The volumes where the level goes from one structure to another, and the table's rows for them: (volume, from, to).
# The level begins in structure 0, and script 40 waits for structure 2.
# The first row, from 0 to 5, leads away from 2, and its volume is the nearest.
STRUCTURE_BOXES = {9: DEFAULT_BOXES[9],
                   20: ((9.0, 6.0, 0.8), 0.0, (1.5, 1.5, 2.0), VOLUME_NONE),
                   21: ((7.0, 8.0, 0.8), 0.0, (1.5, 1.5, 2.0), VOLUME_NONE),
                   22: ((14.0, 9.0, 0.8), 20.0, (1.5, 1.5, 2.0), VOLUME_NONE),
                   23: ((1.0, 5.5, 0.8), 0.0, (1.5, 1.5, 2.0), VOLUME_NONE)}
STRUCTURE_TABLE = ((23, 0, 5), (20, 0, 1), (21, 1, 0), (22, 1, 2))


def structure_world_run(limit=700.0, boxes=STRUCTURE_BOXES, table=STRUCTURE_TABLE, **world):
    """level_world_run() with a StructureWorld: (the world, the level's answer)."""
    w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=StructureWorld, table=table, **world)
    return w, a.level


def volume_wait_thread(thread_id, script, volume):
    """Build a thread waiting for the volume test inside a sleep-until call."""
    test = script_volume_test(volume, VOLUME_HAS_ALL)
    return waiting_thread(thread_id, script, test)


def structure_wait_thread(thread_id, script, index):
    """Build a thread waiting for a particular structure to load."""
    return waiting_thread(thread_id, script, structure_comparison(index))


@check
def structure_waits():
    """The structure index a script waits for, from its thread's call, and the values read for the level's table of structure
    changes."""
    wanted = scripts_read.structure_wanted
    assert wanted(structure_comparison(2)) == 2
    reversed_test = script_call(LEVEL_EQUAL, ("value", LEVEL_BOOLEAN, 3), script_call(CURRENT_STRUCTURE))
    assert wanted(script_call(IF, reversed_test)) == 3
    assert wanted(script_volume_test(9, VOLUME_HAS_ALL)) is None
    specs, row = structures.structure_specs(), structures.STRUCTURE_FIELD_SPEC
    assert specs == ["g_scenario_loaded_structure:u16", "g_scenario->0x130:i32", "g_game_allegiance_globals->0xc6:u16"], specs
    assert row % (structures.STRUCTURE_ROW_SIZE * 3 + 4) == "g_scenario->0x134->0x2e:u16"
    assert not memory.watch_specs(specs + [row % 0x2e])[1]
    return "2 waits read and one that is none; 3 values and the rows"


@check
def level_structure():
    """Checks that --answer-level follows the level's table of structure changes to reach the index a script waits for.
    After volume 9, script 40's expression tests whether the index equals 2. The simulation ends the wait
    at any index of 2 or more. At index 0 the answer skips the nearer row that leads away from 2 and rows
    that start at another index. The unit enters the volume for 0 to 1. Once the answer
    reads 1, it follows the row from 1 to 2. The wait ends and the report gives the table and both changes."""
    w, lv = structure_world_run()
    s = lv.summary()
    assert w.passed_waits() == [9] and [c[0] for c in w.changed] == [1, 3] and w.now == 2, (
        w.passed, w.changed, w.now, [r["what"] for r in lv.rows][-8:])
    hops = [(h["script"], h["index"], h.get("structure")) for h in lv.hops]
    assert hops == [(40, 9, None), (40, 20, [1, 0, 1]), (40, 22, [3, 1, 2])], hops
    changes, tables = s["structure changes"], s["structure tables"]
    assert [c["became"] for c in changes] == [1, 2] and changes[0]["wanted"] == 2, changes
    assert all(c["done at"] is not None for c in changes), changes
    assert tables and tables[0]["now"] == 0 and tables[0]["rows"] == 4, tables
    assert tables[0]["table"][1] == [20, 0, 1] and tables[0]["waiting"] == [40], tables
    text = level_report_text(s, lv.rows)
    for words in ("The level's structure index read 0 at", "its table of structure changes: 4 rows",
                  "A structure change gone for from", "row 3, from 1 to 2 in volume 22; done at",
                  "Script 40's structure change in volume 20"):
        assert words in text, (words, text)
    assert any("the level's structure index went from 0 to 1: the change is done" in r["what"] for r in lv.rows)
    return "volume 9, then the rows from 0 to 1 and from 1 to 2 (done at %.0f and %.0f s)" % tuple(c["done at"] for c in changes)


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
    assert w.passed_waits() == [9] and not w.changed and not lv.summary()["structure changes"]
    return "a dead row left alone, the volumes before an early wait, and no table"


@check
def level_structure_back():
    """After a structure change script 40's thread stays in the list, finished, and another script waits for the index to be 0
    again: no stand for the finished thread, and the row back (volume 21, 2 to 0) is not gone for."""
    boxes = {9: STRUCTURE_BOXES[9], 20: STRUCTURE_BOXES[20], 21: ((5.0, 3.0, 0.8), 0.0, (1.5, 1.5, 2.0), VOLUME_NONE)}
    w, lv = structure_world_run(limit=500.0, boxes=boxes, table=((20, 0, 2), (21, 2, 0)), finished=True, loop=True)
    said = [r["what"] for r in lv.rows]
    assert [c[0] for c in w.changed] == [0] and w.now == 2, (w.changed, w.now, said[-8:])
    assert any("no stand: script 40's thread has finished" in x for x in said) and \
        not any(x.startswith("script 40 goes on") for x in said), said[-12:]
    assert any("row 1 (volume 21, 2 to 0) leads back to a structure the answer's own change left" in x for x in said), said[-12:]
    assert [(h["script"], h["index"]) for h in lv.hops] == [(40, 9), (40, 20)], lv.hops
    return "the finished thread and the row back both left alone"


DORMANT = -2  # The thread sleeps until another script wakes it.


class WaveWorld(StructureWorld):
    """StructureWorld with a script (46) that begins once the structure is WANTED: it waits for volume WAVE, then for the
    structure index to be 0 again (its waves over, the way back let open). The game time runs 30 ticks a second. For the
    first BEFORE seconds the level before is still read: its script 76 waits for volume WAVE, by its own later clock; script
    76 of this level is dormant from then on."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, wave=9, before=0.0, **world):
        StructureWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.wave, self.wave_since, self.wave_at, self.before = wave, None, None, before

    def game_time(self):
        return int(self.t * TICKS_PER_SECOND) + (90000 if self.t < self.before else 0)

    def read(self):
        StructureWorld.read(self)
        if self.now == self.wanted and self.wave_at is None:
            self.wave_since = (self.wave_since or self.t) if self.inside_box(self.wave) else None
            if self.wave_since is not None and self.t - self.wave_since >= 2.0:
                self.wave_at = self.t

    def threads(self):
        if self.t < self.before:
            return [volume_wait_thread(0x004c0009, 76, self.wave)]
        got = StructureWorld.threads(self)
        if self.before:
            got.append((0x004c0001, 76, None, None, DORMANT, []))
        if self.now == self.wanted:
            if self.wave_at:
                got.append(structure_wait_thread(0x002e0006, 46, 0))
            else:
                got.append(volume_wait_thread(0x002e0006, 46, self.wave))
        return got


@check
def level_row_back():
    """Check when the player can follow a table row back to a structure it left.
    A script first seen after the change can keep the return route closed. Here script 46 first waits for
    volume 28. The route opens when that script waits for structure 0 instead.
    A volume wait from script 76 at the end of the previous level cannot keep the route closed."""
    boxes = {9: DEFAULT_BOXES[9], 20: ((6.0, 3.0, 0.8), 0.0, (1.5, 1.5, 2.0), VOLUME_NONE),
             21: ((3.0, 7.0, 0.8), 0.0, (1.5, 1.5, 2.0), VOLUME_NONE),
             28: ((9.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), VOLUME_NONE)}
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
    """Check when a player who resumes a save can follow a route back to another structure.
    The player has seen no structure change since resuming. It waits for the waves script to ask for
    a structure unless it is already near the recorded route to the return volume.
    If the current structure already satisfies the wait, the player requests no change."""
    def asked(index, row, wants=0):
        """The volumes gone for with the structure index at INDEX, a table of one ROW and a script that WANTS an index."""
        lv.structure_now, lv.structure_rows = lambda: index, lambda: [dict(zip(("row", "volume", "from", "to"), row))]
        thread = structure_wait_thread(0x00830000, 387, wants)
        return [x[1] for x in lv.structure_waits([thread], 900.0)]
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
