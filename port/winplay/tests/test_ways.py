"""port/winplay/tests/test_ways.py: the ways of a way file, line by line of the file's words, and walking them."""

import os
import re
import tempfile

from winplay import carriers, geometry, image, memory, player_report
from winplay.player import (
    aim, choosing, common, doors, level, progress, scripts_read, stands, way_files,
    way_search, way_walk)
from winplay.tests.support import HERE, change, check, put_back, scratch_folder
from winplay.tests.worlds import DeviceWorld, VolumeWorld, volume_box
from winplay.tests.level_worlds import (
    BackWorld, LevelWatcher, LevelWorld, SaveWorld, StairWorld, StandWorld, WallWorld, level_world_run,
    stair_level)
from winplay.tests.fight_worlds import FightWatcher, FightWorld, FireWorld, UnitWatcher, fire_world_run


def strip_level():
    """A stand-in level in which a stair is shut toward the unit: two rooms side by side
    with a wall between them and a door at its far end. In the near room a platform 0.5 high lies between the door and the
    stair, railed on the stair's side, so the stair is shut toward it. The stair stands at the wall's other end: a lower
    flight 1.1 wide whose foot is under the box and which rises away from it to a landing 1.0 up, and an upper flight that
    comes back beside it to the upper floor, where the waited box hangs partly over the lower floor. The foot is reached only
    from the far room, by a strip of floor that passes under the landing and the upper flight to the floor under the box:
    through the door, back along the far room, and up the strip. Gives level_world_run's settings and the walked way (WAY:
    world places with heights above the floor)."""
    def r(x0, y0, x1, y1):
        return ((x0, y0), (x1, y1))
    lower = r(18.3, -0.1, 19.4, 2.4)        # rises toward -y: 0.07 at its foot (y 2.4), 1.0 at the landing
    landing = r(17.0, -0.6, 19.4, -0.1)     # 1.2 at the upper flight's end, 1.0 at the lower one's
    upper = r(17.0, -0.1, 17.7, 1.9)        # rises toward +y: 1.2 to 2.0
    over = r(16.5, 1.9, 17.7, 4.4)          # the upper floor's edge, the floor under the box beneath it
    block = r(19.8, -0.4, 23.9, 5.6)        # the platform
    slope = r(20.4, 5.6, 22.2, 7.0)         # onto it from the near room's left side
    surfaces = [(lower, (1.0, 0.0, -0.372)), (landing, (1.2, -0.2 / 2.4, 0.0)), (upper, (1.2, 0.0, 0.4)),
                (over, (2.0, 0.0, 0.0)), (block, (0.5, 0.0, 0.0)), (slope, (0.5, 0.0, -0.5 / 1.4))]
    holes = [lower, block, slope]
    walls = [r(16.5, -6.5, 29.0, -6.5), r(29.0, -6.5, 29.0, 8.0), r(29.0, 8.0, 16.5, 8.0), r(16.5, 8.0, 16.5, -6.5),
             r(19.4, -1.0, 26.5, -1.0), r(28.0, -1.0, 29.0, -1.0),      # between the rooms; the door 26.5 to 28.0
             r(19.8, -1.0, 19.8, 4.4),                                  # the platform's rail on the stair's side
             r(16.5, 4.4, 19.8, 4.4),                                   # the floor under the box, shut to the near room
             r(19.4, -1.0, 19.4, 2.4),                                  # the lower flight's outer side
             r(18.3, -0.1, 18.3, 1.9)]                                  # and its inner side (entered at its foot)
    boxes = {7: ((17.12, 2.77, 3.34), 90.0, (2.02, 3.18, 1.42), 0xffff)}
    way = [(27.25, -0.5, 0.0), (27.2, -2.4, 0.0), (25.3, -3.3, 0.0), (22.7, -4.3, 0.0), (20.4, -3.9, 0.0),
           (18.8, -2.3, 0.0), (17.9, -1.2, 0.0), (17.5, 0.65, 0.0), (17.45, 1.75, 0.0), (17.9, 2.9, 0.0),
           (18.85, 2.8, 0.0), (18.85, 1.5, 0.4), (18.85, 0.3, 0.85), (18.85, -0.35, 1.0), (17.9, -0.35, 1.1),
           (17.35, -0.3, 1.2), (17.35, 0.9, 1.6), (17.35, 1.8, 1.96), (17.0, 2.2, 2.0)]
    return {"boxes": boxes, "walls": tuple(walls), "surfaces": surfaces, "holes": holes,
            "start": [27.25, 0.3, 1.6], "way": way}


@check
def level_way():
    """--level-way: a way kept as places in the player's start frame. The reader takes each kind of line
    and refuses any other by its number; a place goes to the world and back, x forward and y left of the start's facing;
    against the stand-in level of level_stair() a way round the platform, to the stair's foot and up both flights is joined
    at its first place and walked to the box in a fraction of the search's time, from a start line as from the run's own
    first settled read, and with the frame turned; a way whose places lie over each other on two floors is told apart by
    height; a way through a wall is left after its steps back and the search goes on to the box; a way no place of which is
    near is not joined; a hold keeps the walk until the level's script globals read as asked, and ends at its most, and keeps
    every other wait from being gone for; a way led to by another of the file's ways is joined through it; a stand place is
    walked to once its volume's wait has passed (a machine that moves only while the unit stands there); a file for another
    level is not used; avoided places are none of the search's cells; and the kept file of the folder reads, with a way each
    for thirteen volumes whose places follow each other closely, the way to volume 0 led to by those before it. The stand-in
    level of strip_level() ( the stair shut toward the platform, its foot reached only from the
    room beyond a wall) is walked by its way; what the search alone does on it is said in the note; and a finer search that
    gave up goes on from another side only when that is switched on."""
    import math
    text = ("# a comment\nlevel 30\nstart 1.5 -2.0 1.0 90\nway 7  1 2 0  3 4 0.5\nway 7: 5 6 1\n"
            "hold 9  global 3 not 0  global 5 is 0  most 120\navoid 7  4.0 -1.0 1.5\nstand 9: 2.5 1.5 0\nrun 7\n")
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write(text)
        got = way_files.read_ways(path)
        assert got["level"] == 30 and got["start"] == (1.5, -2.0, 1.0, 90.0) and \
            got["ways"] == {7: [[1.0, 2.0, 0.0], [3.0, 4.0, 0.5], [5.0, 6.0, 1.0]]} and \
            got["holds"] == {9: {"tests": [(3, "not", 0), (5, "is", 0)], "most": 120.0}} and \
            got["avoid"] == {7: [(4.0, -1.0, 1.5)]} and got["stands"] == {9: [2.5, 1.5, 0.0]} and \
            got["runs"] == {7} and \
            got["file"] == "way.txt", got
        for bad in ("way 7 1 2\n", "hold 9 global 3 above 0\n", "walk 7 1 2 3\n", "level\n", "hold 9 most 5 6 7 8\n"):
            with open(path, "w") as f:
                f.write("level 30\n" + bad)
            try:
                way_files.read_ways(path)
            except ValueError as e:
                assert "line 2 of way.txt" in str(e), e
            else:
                raise AssertionError("read: %r" % bad)
    # the frame: x forward, y left; a start turned 90 degrees faces the world's +y
    frame = ([1.5, -2.0, 1.0], math.radians(90.0))
    there = geometry.frame_to_world(frame, [2.0, 1.0, 0.5])
    assert all(abs(a - b) < 1e-9 for a, b in zip(there, [0.5, 0.0, 1.5])), there
    assert all(abs(a - b) < 1e-9 for a, b in zip(geometry.world_to_frame(frame, there), [2.0, 1.0, 0.5]))
    assert scripts_read.script_global_spec(37) == "g_hs_global_values->0x44->0x2214:i32" and \
        not memory.watch_specs([scripts_read.script_global_spec(37)])[1]
    # the stand-in stair level: round the platform's east end, under the deck to the lower flight's foot, up it to the
    # landing, across, and up the upper flight (heights above the floor; the unit's centre at the start is 1.0 above it)
    lvl = stair_level()
    sx, sy = lvl["start"][0], lvl["start"][1]
    world = [(1.0, -4.8, 0.0), (3.6, -4.8, 0.0), (3.6, 0.75, 0.0), (0.7, 0.75, 0.0), (-0.7, 0.75, 0.65), (-1.6, 0.75, 1.1),
             (-2.2, 0.8, 1.0), (-2.2, 1.9, 1.0), (-0.9, 1.9, 1.5), (0.4, 1.9, 2.0)]
    places = [[x - sx, y - sy, z] for x, y, z in world]

    def ways(**more):
        got = {"level": None, "start": None, "file": "stand-in", "ways": {7: [list(q) for q in places]},
               "holds": {}, "avoid": {}}
        got.update(more)
        return got
    w0, a0 = level_world_run(limit=1500.0, waits=(7,), kind=StairWorld, **lvl)
    w1, a1 = level_world_run(limit=400.0, waits=(7,), kind=StairWorld, ways=ways(), **lvl)
    s1 = a1.level.summary()["way file"]
    n1 = s1["walked"][0]
    assert w1.passed and w1.passed[0][0] == 7 and w1.top >= 1.9, (w1.passed, w1.top, [r["what"] for r in
                                                                                    a1.level.rows][-12:])
    assert s1["frame from"] == "the run's first settled read" and n1["joined"] == 1 and \
        n1["reached"] >= len(places) - 1 and n1["backs"] == 0 and not a1.level.searches, (s1, a1.level.searches)
    assert not w0.passed or w1.passed[0][1] < 0.5 * w0.passed[0][1], (w0.passed, w1.passed)
    text = "\n".join(player_report.level_text(dict(a1.level.summary(), rows=a1.level.rows)))
    assert "The way file stand-in" in text and "ways to volume 7 (10 places)" in text and \
        "The way to volume 7 from" in text and "joined at place 1" in text, text
    assert any("the way file's way to volume 7: 10 places, joined at place 1" in r["what"] for r in a1.level.rows)
    # strip_level(): the stair shut toward the platform, its foot reached from the
    # far room by the strip under the landing; the way walks it, each place reached, no push failed
    real = strip_level()
    walked = real.pop("way")
    rx, ry = real["start"][0], real["start"][1]
    real_ways = ways()
    real_ways["ways"] = {7: [[x - rx, y - ry, z] for x, y, z in walked]}
    wr, ar = level_world_run(limit=600.0, waits=(7,), kind=StairWorld, ways=real_ways, **real)
    nr = ar.level.summary()["way file"]["walked"][0]
    assert wr.passed and abs(wr.top - 2.0) < 0.01 and nr["joined"] == 1 and nr["failed"] == 0 and \
        nr["reached"] >= len(walked) - 1 and not ar.level.searches, (wr.passed, wr.top, nr)
    # the search alone on it: its finer search stays on the near side, never above the platform (the check's last line says how far it came)
    with put_back():
        change(LEVEL_SEARCH_MOST=2500.0)
        ws, as_ = level_world_run(limit=1500.0, waits=(7,), kind=StairWorld, cell=2.0, **real)
        qs = as_.level.summary()["searches"][0]
        alone = "passed at %.0f s" % ws.passed[0][1] if ws.passed else \
            "not passed in 1,500 s (%d steps, %d finer ones, the unit %.2f up at the most)" % (
                qs["steps"], qs.get("fine", {}).get("steps", 0), ws.top)
        assert qs.get("fine") and qs["fine"]["steps"] > 0, qs
    # a start line: the same places, the frame the file's; and the frame turned a quarter (the places turned back with it)
    w2, a2 = level_world_run(limit=400.0, waits=(7,), kind=StairWorld,
                             ways=ways(start=(sx, sy, lvl["start"][2] - 0.6, 0.0)), **lvl)
    s2 = a2.level.summary()["way file"]
    assert w2.passed and s2["frame from"] == "the way file's start line" and \
        s2["first read"] == [0.0, 0.0, 0.0, 0.0], (w2.passed, s2)
    turned = ways(start=(sx, sy, lvl["start"][2] - 0.6, 90.0))
    turned["ways"][7] = [[q[1], -q[0], q[2]] for q in places]
    w3, a3 = level_world_run(limit=400.0, waits=(7,), kind=StairWorld, ways=turned, **lvl)
    s3 = a3.level.summary()["way file"]
    assert w3.passed and abs(w3.passed[0][1] - w2.passed[0][1]) < 30.0 and abs(s3["first read"][3] + 90.0) < 0.1, (
        w3.passed, w2.passed, s3)
    # joined on the way: a start beside the lower flight's foot joins there, not at the place over it on the upper floor
    # (same flat place, another height)
    over = ways()
    over["ways"][7] = [list(q) for q in places] + [[0.7 - sx, 0.75 - sy, 2.0]]
    lvl4 = dict(lvl, start=[1.2, 0.75, lvl["start"][2]])
    over["start"] = (sx, sy, lvl["start"][2] - 0.6, 0.0)
    w4, a4 = level_world_run(limit=400.0, waits=(7,), kind=StairWorld, ways=over, **lvl4)
    n4 = a4.level.summary()["way file"]["walked"][0]
    assert w4.passed and n4["joined"] in (4, 5), (w4.passed, n4)
    # a way through a wall: steps back, then the way is left and the search finds the box
    boxes = {9: ((8.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    walls = (((4.0, -6.0), (4.0, 3.0)),)
    blocked = ways()
    blocked["ways"] = {9: [[2.0, 0.0, 0.0], [3.5, 0.0, 0.0], [6.0, 0.0, 0.0]]}
    w5, a5 = level_world_run(limit=900.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, ways=blocked)
    n5 = a5.level.summary()["way file"]["walked"][0]
    assert w5.passed and n5["backs"] >= 1 and "gained nothing on place 3" in n5["ended"] and a5.level.searches, (
        w5.passed, n5, [r["what"] for r in a5.level.rows][-10:])
    # a place whose height the unit never has (the run that walked the way read it in mid fall): the unit comes under it, and
    # goes on at the next place ahead whose height fits, with no step back
    drop = ways()
    drop["ways"] = {9: [[1.0, 0.0, 0.0], [2.0, 0.5, 1.5], [2.6, 1.2, 0.0], [3.0, 2.0, 0.0]]}
    wd, ad = level_world_run(limit=300.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             ways=drop)
    nd = ad.level.summary()["way file"]["walked"][0]
    assert wd.passed and nd["backs"] == 0 and nd.get("rejoined") == 1 and not ad.level.searches, (wd.passed, nd)
    assert "on at place 3" in "\n".join(r["what"] for r in ad.level.rows)
    # the wall is a door that opens later: the wait left alone after the way and the search failed is gone for again, nothing
    # else being left
    #, and passes
    class LaterWorld(WallWorld):
        def read(self):
            if self.t >= 330.0:
                self.walls = []
            WallWorld.read(self)
    with put_back():
        change(LEVEL_SEARCH_MOST=60.0)
        wl, al = level_world_run(limit=700.0, boxes=boxes, waits=(9,), kind=LaterWorld,
                                 walls=(((4.0, -30.0), (4.0, 30.0)),), ways=blocked)
    again = [r["what"] for r in al.level.rows if "gone for again" in r["what"]]
    assert wl.passed and wl.passed[0][1] > 330.0 and 1 <= len(again) <= choosing.WAY_AGAIN, (
        wl.passed, again, [r["what"] for r in al.level.rows][-8:])
    # a low sill across the way that only a jump passes (a push that gained nothing is followed by one with a jump)
    class SillWorld(WallWorld):
        def __init__(self, *args, **kw):
            self.jump_lines, self.up, self.crossed = set(), 0, None
            WallWorld.__init__(self, *args, **kw)
            self.sill = self.walls

        def play(self, now, steps):
            self.jump_lines.update(s[0] for s in steps if s[1] == "press" and s[2][0] == "a-button")
            return WallWorld.play(self, now, steps)

        def read(self):
            self.up = 4 if self.held and self.held_line in self.jump_lines else max(0, self.up - 1)
            self.walls = [] if self.up else self.sill
            WallWorld.read(self)
            if self.crossed is None and self.unit()[0] > 4.1:
                self.crossed = self.t
    # (the place before the sill 0.15 from its foot: each try from it creeps to the foot)
    over_sill = ways()
    over_sill["ways"] = {9: [[2.0, 0.0, 0.0], [3.85, 0.0, 0.0], [6.5, 0.0, 0.0]]}
    wj, aj = level_world_run(limit=300.0, boxes=boxes, waits=(9,), kind=SillWorld, walls=(((4.0, -9.0), (4.0, 9.0)),),
                             ways=over_sill)
    nj = aj.level.summary()["way file"]["walked"][0]
    assert wj.passed and wj.crossed and nj.get("jumps", 0) >= 1 and nj["backs"] <= 1 and not aj.level.searches, (
        wj.passed, wj.crossed, nj, [r["what"] for r in aj.level.rows][-10:])
    assert "jump" in "\n".join(player_report.level_text(dict(aj.level.summary(), rows=aj.level.rows)))

    # a place marked as jumped to: every push at it is a crouched jump, the first one over the sill, and
    # none is made at the places before and after it
    class CrouchWorld(SillWorld):
        def play(self, now, steps):
            pressed.append([s[2][0] for s in steps if s[1] == "press"])
            assert ["left", "0", "0"] == steps[-1][2] or not pressed[-1], steps
            return SillWorld.play(self, now, steps)
    pressed, over_sill = [], dict(over_sill, jumps={9: [[6.5, 0.0, 0.0]]})
    wk, ak = level_world_run(limit=300.0, boxes=boxes, waits=(9,), kind=CrouchWorld,
                             walls=(((4.0, -9.0), (4.0, 9.0)),), ways=over_sill)
    nk = ak.level.summary()["way file"]["walked"][0]
    jumped = [q for q in pressed if q]
    assert wk.passed and wk.crossed and nk["backs"] == 0 and 1 <= len(jumped) <= 5 and \
        all(q == ["a-button", "left-thumb"] for q in jumped) and nk["jumps"] == len(jumped) and \
        wk.crossed <= wj.crossed + 12.0, (wk.passed, wk.crossed, wj.crossed, nk, pressed)
    assert any("with a crouched jump" in r["what"] for r in ak.level.rows)
    # no place near: not joined, answered without the file
    far = ways()
    far["ways"] = {9: [[40.0, 40.0, 0.0], [41.0, 40.0, 0.0]]}
    w6, a6 = level_world_run(limit=300.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             ways=far)
    n6 = a6.level.summary()["way file"]["walked"][0]
    assert w6.passed and n6["joined"] is None and "no place of it within" in n6["ended"], (w6.passed, n6)
    # a way no place of which is near, led to by another of the file's ways (its last place by this one's first): joined at
    # that one's place and walked through both (a unit set back to an earlier place)
    link = ways()
    link["ways"] = {9: [[7.0, 0.0, 0.0], [8.0, 0.0, 0.0], [9.0, 0.0, 0.0]],
                    77: [[1.0, 0.0, 0.0], [3.0, 0.0, 0.0], [5.0, 0.0, 0.0], [6.5, 0.0, 0.0]],
                    78: [[20.0, 0.0, 0.0], [21.0, 0.0, 0.0]]}
    far_box = {9: ((9.0, 0.0, 0.8), 0.0, (0.6, 0.6, 2.0), 0xffff)}
    w6b, a6b = level_world_run(limit=300.0, boxes=far_box, waits=(9,), ways=link)
    n6b = a6b.level.summary()["way file"]["walked"][0]
    assert w6b.passed and n6b["joined"] == 1 and n6b["places"] == 7 and n6b["with the ways to"] == [77] and \
        n6b["reached"] >= 5 and not a6b.level.searches, (w6b.passed, n6b)
    text6b = "\n".join(player_report.level_text(dict(a6b.level.summary(), rows=a6b.level.rows)))
    assert "The way to volume 9 (after the file's way to 77) from" in text6b, text6b
    del link["ways"][77]
    w6c, a6c = level_world_run(limit=300.0, boxes=far_box, waits=(9,), ways=link)
    n6c = a6c.level.summary()["way file"]["walked"][0]
    assert w6c.passed and n6c["joined"] is None and "with the ways to" not in n6c, (w6c.passed, n6c)
    # another level's file
    w7, a7 = level_world_run(limit=300.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             ways=dict(far, level=99))
    s7 = a7.level.summary()["way file"]
    assert w7.passed and not s7["walked"] and "this one has 30" in s7["not used"], s7
    # a hold: the walk to volume 9 begins only once global 3 is set and global 5 reads 0
    class HeldWorld(LevelWorld):
        script_globals = {3: lambda t: 1 if t >= 60.0 else 0, 5: lambda t: 0 if t >= 110.0 or t < 30.0 else 1}
    held = ways(holds={9: {"tests": [(3, "not", 0), (5, "is", 0)], "most": 300.0}})
    held["ways"] = {}
    w8, a8 = level_world_run(limit=400.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             kind=HeldWorld, ways=held)
    h8 = a8.level.summary()["way file"]["held"]
    assert w8.passed and w8.passed[0][1] > 110.0 and len(h8) == 1 and 109.0 <= h8[0]["to"] <= 116.0 and \
        "read as asked (1, 0)" in h8[0]["why"] and a8.level.hops[0]["read at"] >= 109.0, (w8.passed, h8)
    text8 = "\n".join(player_report.level_text(dict(a8.level.summary(), rows=a8.level.rows)))
    assert "A hold on script 40's volume 9 (global 3 not 0 and global 5 is 0; 300 s at most)" in text8, text8
    # the hold with another script's wait nearer the unit all the while: nothing is gone for until the hold ends, and then the held wait first
    near_box = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((0.5, -1.5, 0.8), 0.0, (0.4, 0.4, 2.0), 0xffff)}
    w8b, a8b = level_world_run(limit=400.0, boxes=near_box, waits=(9,), kind=HeldWorld, ways=held, also=(42, 12))
    h8b = a8b.level.summary()["way file"]["held"]
    assert w8b.passed and w8b.passed[0][1] > 110.0 and len(h8b) == 1 and 109.0 <= h8b[0]["to"] <= 116.0 and \
        a8b.level.hops[0]["index"] == 9 and a8b.level.hops[0]["read at"] >= 109.0 and \
        [h["index"] for h in a8b.level.hops] == [9, 12] and a8b.level.hops[1]["read at"] > w8b.passed[0][1], (
            w8b.passed, h8b, a8b.level.hops[:2])
    held["holds"][9]["most"] = 50.0

    class NeverWorld(LevelWorld):
        script_globals = {3: 0, 5: 1}
    w9, a9 = level_world_run(limit=400.0, boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                             kind=NeverWorld, ways=held)
    h9 = a9.level.summary()["way file"]["held"]
    assert w9.passed and len(h9) == 1 and "held 5" in h9[0]["why"] and 68.0 <= h9[0]["to"] <= 78.0, (w9.passed, h9)
    # a stand place: after volume 9's wait the script waits for a machine that moves only while the unit is within 0.5 of one
    # place of the box; the straight walk ends elsewhere in the box, and the file's stand line
    # leads there
    class PlaceWorld(StandWorld):
        spot = (3.6, 2.6)

        def __init__(self, start, boxes, waits_for, scene_end=20.0, also=None, **world):
            StandWorld.__init__(self, start, boxes, waits_for, scene_end=scene_end, also=also, **world)

        def read(self):
            if not self.waits or self.waits[0] != "machine":
                LevelWorld.read(self)
                return
            VolumeWorld.read(self)
            if self.left_s is None:
                self.left_s = self.seconds
            if geometry.flat(self.unit(), self.spot) <= 0.5:
                self.left_s -= self.FRAME
            if self.left_s <= 0:
                self.passed.append((self.waits.pop(0), round(self.t, 1)))
                self.left_s = None
    spot_boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 15: ((7.0, 3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    stood = ways(stands={9: [3.6, 2.6, 0.0]})
    stood["ways"] = {}
    wa, aa = level_world_run(limit=300.0, boxes=spot_boxes, waits=(9, "machine", 15), kind=PlaceWorld, ways=stood)
    na = aa.level.summary()["way file"]["stood"]
    assert [k for k, _ in wa.passed] == [9, "machine", 15] and len(na) == 1 and na[0]["volume"] == 9 and \
        na[0]["from"] > 0.5 and 1 <= na[0]["pushes"] <= stands.STAND_PUSHES and \
        na[0]["ended"] == "the unit stands there" and na[0]["left"] <= common.WAY_AT, (wa.passed, na)
    texta = "\n".join(player_report.level_text(dict(aa.level.summary(), rows=aa.level.rows)))
    assert "The stand place after volume 9's wait, from" in texta and "stand places after 9;" in texta, texta
    del stood["stands"]
    wb, ab = level_world_run(limit=300.0, boxes=spot_boxes, waits=(9, "machine", 15), kind=PlaceWorld, ways=stood)
    assert [k for k, _ in wb.passed] == [9] and not ab.level.summary()["way file"]["stood"], wb.passed
    # a stand place out of reach is not walked to
    stood["stands"] = {9: [30.0, 2.6, 0.0]}
    wc, ac = level_world_run(limit=120.0, boxes=spot_boxes, waits=(9, "machine", 15), kind=PlaceWorld, ways=stood)
    nc = ac.level.summary()["way file"]["stood"]
    assert len(nc) == 1 and nc[0]["pushes"] == 0 and "out of reach" in nc[0]["ended"], nc
    # avoided places: none of the search's cells, and no plan through them
    box = volume_box([6.0, 0.0, 0.8], 0.0, [1.0, 1.0, 2.0])
    plain = way_search.WaySearch([0.0, 0.0, 1.0], box[0], box[1], box[2], [1.0, 1.0, 2.0], 1.0)
    round_ = way_search.WaySearch([0.0, 0.0, 1.0], box[0], box[1], box[2], [1.0, 1.0, 2.0], 1.0, avoid=[(3.0, 0.0, 1.2)])
    assert plain.within((3, 0)) and not round_.within((3, 0)) and not round_.within((3, 1)) and \
        round_.within((3, 2)) and round_.summary()["avoided"] == 1
    way_a, way_b = plain.plan((0, 0, 0)), round_.plan((0, 0, 0))
    assert way_a and way_b and (3, 0, 0) in way_a and not any(n[:2] in ((3, 0), (3, 1), (3, -1)) for n in way_b), (
        way_a, way_b)
    # the kept file
    kept = way_files.read_ways(os.path.join(HERE, "ways", "level-way.txt"))
    assert kept["level"] == 52 and kept["start"] is not None and \
        sorted(kept["ways"]) == [0, 2, 4, 7, 8, 9, 10, 12, 13, 16, 17, 18, 19, 20, 21, 24, 26, 29, 31, 32, 34, 35, 39, 40,
                                 41, 42, 43, 45, 46] and \
        sorted(kept["holds"]) == [13] and \
        kept["afters"] == {16: {"tests": [(31, "not", 0)], "most": 600.0}} and \
        kept["onwards"] == {15: (45, 40.0), 2: (43, 0.0), 17: (41, 0.0), 43: (42, 0.0), 42: (17, 0.0), 41: (40, 0.0),
                             40: (39, 0.0), 39: (18, 0.0), 18: (24, 0.0), 24: (19, 0.0), 19: (20, 0.0),
                             20: (32, 0.0), 32: (34, 0.0), 34: (35, 0.0), 35: (4, 0.0),
                             4: (29, 0.0), 29: (21, 40.0), 23: (21, 0.0),
                             31: (26, 0.0)} and \
        all(q in kept["ways"][v] for v, places in kept["jumps"].items() for q in places) and \
        sorted(kept["jumps"]) == [24, 39] and [c["volume"] for c in kept["covers"]] == [
            21, 31, 31, 22, 22] and \
        all(len(c["box"]) in (4, 6) and all(len(q) == 3 for q in c["places"]) for c in kept["covers"]) and \
        [t[0] for t in kept["holds"][13]["tests"]] == [21, 19] and sorted(kept["avoid"]) == [0] and \
        sorted(kept["stands"]) == [28] and kept["runs"] == {
            2, 4, 16, 17, 18, 19, 20, 24, 26, 31, 32, 39, 40, 41, 42, 43}, kept
    longest = max(geometry.flat(a, b) for q in kept["ways"].values() for a, b in zip(q, q[1:]))
    assert longest <= 3.5 and all(len(q) >= 4 for q in kept["ways"].values()), longest
    # The way to volume 0 is led to by the ways to 10, 9, 8, 7, 13 and 12, so a unit set back anywhere on them joins it
    assert level.LevelAnswer.linked_way(0, kept)[1] == [0, 10, 9, 8, 7, 13, 12], level.LevelAnswer.linked_way(0, kept)[1]
    # The lift past the last structure change is come to by the gun's arm, which 31's way leads out on
    assert level.LevelAnswer.linked_way(26, kept)[1][:4] == [26, 31, 21, 29], level.LevelAnswer.linked_way(26, kept)[1]
    # Past the structure change 45, 16, 46 and 2 in turn, and past the change back 43 and 42
    assert level.LevelAnswer.linked_way(42, kept)[1] == [42, 43, 2, 46, 16, 45, 0, 10, 9, 8, 7, 13, 12], \
        level.LevelAnswer.linked_way(42, kept)[1]
    # And on to 20, one after the other (to 4, and in the structure after it to 29, 21 and 31)
    assert level.LevelAnswer.linked_way(31, kept)[1][:16] == [
        31, 21, 29, 4, 35, 34, 32, 20, 19, 24, 18, 39, 40, 41, 17, 42], level.LevelAnswer.linked_way(31, kept)[1]
    with open(os.path.join(HERE, "ways", "level-way.txt"), encoding="ascii") as f:
        words = set(re.findall(r"[a-z_]+\.map|maps[\\/]", f.read().lower()))
    assert not words, words
    return "the stair by the way in %.0f s (the search alone: %s); the rebuilt stand-in by its way in %.0f s " \
        "(%d pushes; the search alone: %s); a start line, a turned frame, a join by " \
        "height, a walled way left for the search (%d steps back), a hold of %.0f s and one ended at its most, " \
        "a stand place walked to in %d push(es), avoided cells, and the kept file's %d places" % (
            w1.passed[0][1], "%.0f s" % w0.passed[0][1] if w0.passed else "not in 1,500 s", wr.passed[0][1],
            nr["pushes"], alone, n5["backs"],
            h8[0]["to"] - h8[0]["from"], na[0]["pushes"], sum(len(q) for q in kept["ways"].values()))


class LedgeWorld(WallWorld):
    """WallWorld with a landing HIGH above the floor from x EDGE on:
     its face stops the player, but for the push of a crouched jump
    that began within CLOSE of x FROM. A walk back over the edge falls."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, edge=3.1, frm=2.65, close=0.2, high=1.0, **world):
        self.edge, self.frm, self.close, self.high = edge, frm, close, high
        self.leaps, self.good, self.landed = [], set(), None
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, walls=(((edge, -30.0), (edge, 30.0)),), **world)
        self.base = self.eye[2]

    def play(self, now, steps):
        names = [s[2][0] for s in steps if s[1] == "press"]
        if "a-button" in names:
            self.leaps.append(round(self.unit()[0], 2))
            if "left-thumb" in names and abs(self.unit()[0] - self.frm) <= self.close:
                self.good.update(s[0] for s in steps)
        return WallWorld.play(self, now, steps)

    def settle(self):
        keep, up = self.walls, self.eye[2] > self.base + 0.5
        if up or self.held and self.held_line in self.good:
            self.walls = []
        WallWorld.settle(self)
        self.walls = keep
        self.eye[2] = self.base + (self.high if self.eye[0] > self.edge else 0.0)
        if self.landed is None and self.eye[0] > self.edge:
            self.landed = self.t


@check
def level_leap():
    """The run-up of a jumped leg: a landing 1.0 up that only a crouched jump begun within 0.2 of one place reaches. The
    place before a `jump` line's is come to by short pushes until the unit is as far from the landing as it is, 0.15 less or
    0.1 more, the jump is made from there, and one that was not up is made again from there and not from the landing's foot;
    the wait on the landing passes. With the run-up's place 0.45 too near, every jump fails: the tries are counted, and the
    way is left."""
    boxes = {9: ((7.0, 0.0, 1.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    got = {}
    for name, frm, close in (("right", 2.65, 0.2), ("narrow", 2.65, 0.08), ("wrong", 2.2, 0.2)):
        ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.65, 0.0, 0.0], [3.4, 0.0, 1.0], [7.0, 0.0, 1.0]]}, "holds": {},
                "avoid": {}, "level": None, "start": None, "file": "a way", "jumps": {9: [[3.4, 0.0, 1.0]]}, "runs": [9]}
        w, a = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=LedgeWorld, ways=ways, frm=frm, close=close)
        got[name] = (w, a, a.level.summary()["way file"]["walked"][0])
    w, a, n = got["right"]
    assert w.passed and w.landed and w.landed < 60.0 and all(abs(x - 2.65) <= 0.2 for x in w.leaps) and \
        n["jumps"] == len(w.leaps) <= 3 and n["backs"] == 0, (w.passed, w.landed, w.leaps, n)
    w, a, n = got["narrow"]
    assert n["jumps"] >= 1 and all(abs(x - 2.65) <= 0.2 for x in w.leaps[:way_walk.WAY_LEAPS]) and \
        (w.landed is not None or n.get("leaps again", 0) >= 3), (w.passed, w.landed, w.leaps, n)
    w, a, n = got["wrong"]
    rows = [r["what"] for r in a.level.rows]
    assert not w.passed and n.get("leaps again") == way_walk.WAY_LEAPS and n["ended"] and \
        any("was not up" in r and "again from place 2" in r for r in rows), (w.leaps, n, rows[-6:])
    return "up at %.1f s from %s; %d tries again from a run-up too near" % (
        got["right"][0].landed, got["right"][0].leaps, n["leaps again"])


class GapWorld(WallWorld):
    """WallWorld with a gap in the floor from x 3.0 to 3.9: it is crossed only by a jump begun from 2.4 to 3.0 with at least
    0.3 run before it in the same push, and not crouched; any other walk into it falls 3. The landing takes the stick's push
    away."""

    def __init__(self, *args, **world):
        WallWorld.__init__(self, *args, **world)
        self.base, self.hops, self.air, self.leaps, self.falls, self.landed = self.eye[2], {}, False, [], 0, None

    def play(self, now, steps):
        for s in steps:
            if s[1] == "press" and s[2][0] == "a-button":
                self.hops[s[0]] = (self.unit()[0], any(q[1] == "press" and q[2][0] == "left-thumb" for q in steps))
        return WallWorld.play(self, now, steps)

    def settle(self):
        WallWorld.settle(self)
        x = self.eye[0]
        if self.held and self.held_line in self.hops:
            frm, crouched = self.hops.pop(self.held_line)
            self.leaps.append((round(frm, 2), round(x, 2)))
            self.air = not crouched and 2.4 <= x <= 3.0 and x - frm >= 0.3
        if 3.0 < x < 3.9:
            if not self.air and self.eye[2] == self.base:
                self.falls += 1
            self.eye[2] = self.base if self.air else self.base - 3.0
        else:
            self.eye[2] = self.base
            if x >= 3.9 and self.landed is None:
                self.landed = self.t
                self.air, self.sticks["left"] = False, (0.0, 0.0)


class SlowGapWorld(GapWorld):
    """GapWorld in which a fall takes a while, and the unit stays over the gap in it: it is at the far side's height for some
    reads."""

    def settle(self):
        GapWorld.settle(self)
        if self.eye[2] < self.base or getattr(self, "down", 0.0):
            self.down = min(3.0, getattr(self, "down", 0.0) + (0.2 if self.sticks["left"] == (0.0, 0.0) else 0.0))
            self.eye[0], self.eye[2] = min(max(self.eye[0], 3.4), 3.8), self.base - self.down


@check
def level_leap_run():
    """A leap: a gap that only a plain jump with a run before it crosses. With the file's `leap` line the place before it is
    come to as before a crouched jump, the unit runs the line's distance, jumps and holds the stick to the landing; with a
    `jump` line in its place it falls each time. A way file's line is read with the distance and without."""
    boxes = {9: ((5.5, 0.0, 0.8), 0.0, (0.8, 1.0, 2.0), 0xffff)}
    base = {"ways": {9: [[1.0, 0.0, 0.0], [2.1, 0.0, 0.0], [4.3, 0.0, 0.0], [5.5, 0.0, 0.0]]}, "holds": {}, "avoid": {},
            "level": None, "start": None, "file": "a way", "runs": [9]}
    w, a = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=GapWorld,
                           ways=dict(base, leaps={9: [([4.3, 0.0, 0.0], 0.6)]}))
    rows = [r["what"] for r in a.level.rows]
    assert w.passed and not w.falls and len(w.leaps) == 1 and any("a run of " in r and "and a jump" in r for r in rows), (
        w.passed, w.falls, w.leaps, [r for r in rows if "way" in r][-12:])
    # a landing short of its place: the rest is walked, not leapt, and nothing leads back over the gap
    far = {9: [[1.0, 0.0, 0.0], [2.1, 0.0, 0.0], [4.9, 0.0, 0.0], [5.5, 0.0, 0.0]]}
    s, e = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=GapWorld,
                           ways=dict(base, ways=far, leaps={9: [([4.9, 0.0, 0.0], 0.6)]}))
    n = e.level.summary()["way file"]["walked"][0]
    assert s.passed and not s.falls and len(s.leaps) == 1 and n["leaps landed"] == 1, (s.passed, s.falls, s.leaps, n)
    # a fall past the landing's height, short of it, is no landing (the rule left out: it is taken for one)
    keep, landed = way_walk.WAY_LEAP_WAIT, []
    with put_back():
        for wait in (keep, 0.0):
            change(WAY_LEAP_WAIT=wait)
            _, f = level_world_run(limit=60.0, boxes=boxes, waits=(9,), kind=SlowGapWorld,
                                   ways=dict(base, ways=far, leaps={9: [([4.9, 0.0, 0.0], 0.0)]}))
            landed.append(sum(n.get("leaps landed", 0) for n in f.level.summary()["way file"]["walked"]))
    assert landed[0] == 0 and landed[1] >= 1, landed
    c, b = level_world_run(limit=60.0, boxes=boxes, waits=(9,), kind=GapWorld, ways=dict(base, jumps={9: [[4.3, 0.0, 0.0]]}))
    assert not c.passed and c.falls >= 1 and any("was not up" in r["what"] for r in b.level.rows), (c.passed, c.falls)
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nway 9  1 0 0  2.1 0 0  4.3 0 0  5.5 0 0\nleap 9  4.3 0 0  0.6\nleap 9: 5.5 0 0\n")
        got = way_files.read_ways(path)["leaps"]
    assert got == {9: [([4.3, 0.0, 0.0], 0.6), ([5.5, 0.0, 0.0], common.WAY_LEAP_RUN)]}, got
    return "over at %.1f s, jumped at %.2f after a run from %.2f; %d falls with a crouched jump from standing" % (
        w.landed, w.leaps[0][1], w.leaps[0][0], c.falls)


class ThingWorld(WallWorld):
    """WallWorld with a loose thing 0.88 high on the floor over x 3.0 to 4.0: the player's unit steps up onto it and down
    again."""
    high = 0.88

    def settle(self):
        if not hasattr(self, "ground"):
            self.ground = self.eye[2]
        WallWorld.settle(self)
        self.eye[2] = self.ground + (self.high if 3.0 <= self.eye[0] <= 4.0 else 0.0)


@check
def level_thing():
    """A loose thing on a place of the way: the unit stands 0.88 over the place, on the thing, and is at it: the way goes on
    with no failed push, and the wait passes. With no more room up than down (0.6) the way is given up there."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    keep, got = way_walk.WAY_OVER, []
    with put_back():
        for over in (keep, common.WAY_HIGH):
            change(WAY_OVER=over)
            ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.4, 0.0, 0.0], [3.5, 0.0, 0.0], [4.8, 0.0, 0.0], [7.0, 0.0, 0.0]]},
                    "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
            w, a = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=ThingWorld, ways=ways)
            got.append((w, a.level.summary()["way file"]["walked"][0]))
    (w, n), (w2, n2) = got
    assert w.passed and n["failed"] == 0 and n["backs"] == 0, (w.passed, n)
    assert n2["failed"] >= 3 or n2["backs"] > 0, n2
    return "over the thing and on, volume 9 at %.0f s with no failed push; with 0.6 up %d failed, %d steps back" % (
        w.passed[0][1], n2["failed"], n2["backs"])


@check
def level_way_first():
    """A wait the way file has a way for, with a place of the way near the unit, goes before another script's nearer wait
    that has none; the answer says so once;
    without the rule the nearer wait goes first, and so it does when only a way linked before the wait's own way is near the
    unit. Of two waits with ways, the one whose way leads to the other's goes first."""
    boxes = {9: ((2.5, -1.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((-3.0, 4.0, 0.8), 0.0, (1.2, 1.2, 2.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "first.txt", "holds": {}, "avoid": {},
            "stands": {}, "ways": {12: [[0.5, 0.5, 0.0], [-1.0, 2.0, 0.0], [-2.5, 3.5, 0.0]]}}
    w, a = level_world_run(200.0, boxes=boxes, waits=(12,), also=(42, 9), ways=ways)
    lv = a.level
    hops = [h["index"] for h in lv.hops]
    assert hops[:1] == [12] and [p[0] for p in w.passed] == [12], (hops, w.passed)
    assert lv.summary()["way first"] == [[40, 12]], lv.summary()["way first"]
    assert sum(1 for r in lv.rows if "goes first: the way file has a way to it near the unit" in r["what"]) == 1
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "script 40's wait for volume 12 went first" in text, text
    # only the wait's own way counts: way 5 leads into way 12, whose own places are all beyond WAY_JOIN
    linked = dict(ways, ways={5: [[0.5, 0.5, 0.0], [-1.5, 2.5, 0.0], [-2.2, 3.0, 0.0]],
                              12: [[-2.8, 3.6, 0.0], [-3.0, 4.0, 0.0]]})
    assert level.LevelAnswer.linked_way(12, linked)[1] == [12, 5]
    w3, a3 = level_world_run(60.0, boxes=boxes, waits=(12,), also=(42, 9), ways=linked)
    assert [h["index"] for h in a3.level.hops][:1] == [9] and a3.level.summary()["way first"] == [], (
        [h["index"] for h in a3.level.hops], a3.level.summary()["way first"])
    # Both waits with a way near, 12's leading to 9's: 12 first, though 9 is nearer
    led = dict(ways, ways={12: [[0.5, 0.5, 0.0], [-1.0, 2.0, 0.0], [-2.5, 3.5, 0.0]],
                           9: [[-2.5, 3.5, 0.0], [0.0, 1.5, 0.0], [2.5, -1.0, 0.0]]})
    assert level.LevelAnswer.linked_way(9, led)[1] == [9, 12]
    w4, a4 = level_world_run(200.0, boxes=boxes, waits=(12,), also=(42, 9), ways=led)
    assert [h["index"] for h in a4.level.hops][:2] == [12, 9] and [p[0] for p in w4.passed][:1] == [12], (
        [h["index"] for h in a4.level.hops], w4.passed)

    # The wait with a way near shows only once the other is gone for: that one is dropped
    class SlowScripts(LevelWorld):
        def threads(self):
            return [t for t in LevelWorld.threads(self) if t[1] != 42 or self.t >= 26.0]
    far = {9: ((14.0, -9.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: boxes[12]}
    go = lambda: level_world_run(90.0, boxes=far, waits=(9,), also=(42, 12), ways=ways, kind=SlowScripts)[1].level
    lv5 = go()
    assert [h["index"] for h in lv5.hops][:2] == [9, 12] and lv5.hops[0]["dropped"] <= 32.0 and \
        lv5.hops[1]["inside at"] is not None, lv5.hops
    with put_back():
        level.LevelAnswer.waits_by_way = lambda self, tests, second, r: []
        assert [h["index"] for h in go().hops] == [9]
    return "volume 12 by its way first (passed at %.0f s), the nearer volume 9 first without the rule, and " \
        "with only a way linked before it near; of two ways the one that leads to the other first" % w.passed[0][1]


@check
def level_reread():
    """A way file that changes during the run is read again before the next wait is gone for, and its new way walked; one
    that is no way file any more leaves the ways as they were."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((0.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    with scratch_folder(prefix="winplay-ways-") as folder:
        path = os.path.join(folder, "ways.txt")
        first, second = "start 0 0 0.9 0\nway 9  1.0 0.6 0.0  2.0 1.4 0.0\n", "way 12  2.4 2.6 0.0  1.2 3.8 0.0\n"

        def run_with(later):
            with open(path, "w", encoding="utf-8") as f:
                f.write(first)

            class NewsWorld(LevelWorld):
                told = False

                def read(self):
                    LevelWorld.read(self)
                    if self.passed and not self.told:
                        self.told = True
                        with open(path, "w", encoding="utf-8") as f:
                            f.write(later)
                        os.utime(path, ns=(1, 1))
            return level_world_run(limit=300.0, boxes=boxes, waits=(9, 12), kind=NewsWorld, ways=way_files.read_ways(path))
        w, a = run_with(first + second)
        s = a.level.summary()["way file"]
        assert [p[0] for p in w.passed] == [9, 12] and [n["volume"] for n in s["walked"]] == [9, 12] and \
            len(s["read again"]) == 1 and s["read again"][0][1] == [12], (w.passed, s)
        text = "\n".join(player_report.level_text(dict(a.level.summary(), rows=a.level.rows)))
        assert "read again at" in text and "(ways new or changed: 12)" in text, text
        w2, a2 = run_with("no way file\n")
        s2 = a2.level.summary()["way file"]
        assert [p[0] for p in w2.passed] == [9, 12] and not s2["read again"] and list(s2["ways"]) == ["9"] and \
            any("changed and is not used" in r["what"] for r in a2.level.rows), (w2.passed, s2)
    return "read again at %.0f s, the way to volume 12 walked from %.0f s; a spoilt file not used" % (
        s["read again"][0][0], s["walked"][1]["run second"])


@check
def level_onward():
    """A way file's line "onward V W": a stand after V's wait that lasts walks the way to W, once; what the script waits for
    (here a machine that moves only for a unit at that way's end) comes, and the script's next wait is answered. Without the
    line the unit stands."""
    class DoorWorld(StandWorld):
        def read(self):
            if self.waits and self.waits[0] == "machine":
                VolumeWorld.read(self)
                if geometry.flat(self.unit(), (5.0, 0.0)) <= 0.6:
                    self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            StandWorld.read(self)
    boxes = {9: ((1.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 15: ((8.0, -3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    way = lambda more: dict({"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0], [4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]}}, **more)
    go = lambda more: level_world_run(limit=260.0, boxes=boxes, waits=(9, "machine", 15), kind=DoorWorld,
                                      ways=way(more))
    w, a = go({"onwards": {9: (25, 40.0)}})
    s = a.level.summary()
    walked = [n for n in s["way file"]["walked"] if n["volume"] == 25]
    assert [p[0] for p in w.passed] == [9, "machine", 15] and len(walked) == 1 and \
        walked[0]["run second"] >= w.passed[0][1] + 38.0 and s["stands"][0].get("onward") == 25, (
            w.passed, walked, s["stands"], [r["what"] for r in a.level.rows][-8:])
    assert any("the way file's way to volume 25 is walked meanwhile" in r["what"] for r in a.level.rows)
    w2, a2 = go({})
    assert [p[0] for p in w2.passed] == [9] and not a2.level.summary()["way file"]["walked"], w2.passed
    # with 0 seconds the way on is begun in volume 9's box, not when its wait is seen gone; and a wait that has not passed by
    # that way's end is gone for again, and then stood for
    w3, a3 = go({"onwards": {9: (25, 0.0)}})
    s3 = a3.level.summary()
    walked3 = [n for n in s3["way file"]["walked"] if n["volume"] == 25]
    assert [p[0] for p in w3.passed] == [9, "machine", 15] and len(walked3) == 1 and \
        walked3[0]["run second"] <= w3.passed[0][1] + 3.0 < s3["hops"][0]["passed at"] and \
        s3["hops"][0]["through"] == 25 and w3.passed[1][1] < w.passed[1][1] - 25.0, (
            w3.passed, walked3, s3["hops"][:2], [r["what"] for r in a3.level.rows][-12:])

    # and it is walked to its end though the script ends with that wait
    w5, a5 = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=DoorWorld, also=None,
                             ways=way({"onwards": {9: (25, 0.0)}}))
    ended = [n["ended"] for n in a5.level.summary()["way file"]["walked"] if n["volume"] == 25]
    assert ended == ["walked to its end"] and geometry.flat(w5.unit(), (5.0, 0.0)) <= 0.8, (
        ended, w5.unit(), [r["what"] for r in a5.level.rows][-8:])

    # The wait passes before the unit is seen in its box, and its script ends with it: begun then, once
    with put_back():
        level.LevelAnswer.walk_through = lambda self, second, r: False
        w10, a10 = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=DoorWorld, also=None,
                                   ways=way({"onwards": {9: (25, 0.0)}}))
    ended = [n["ended"] for n in a10.level.summary()["way file"]["walked"] if n["volume"] == 25]
    assert ended == ["walked to its end"] and geometry.flat(w10.unit(), (5.0, 0.0)) <= 0.8 and any(
        "before the unit was seen in its box" in r["what"] for r in a10.level.rows), (
            ended, w10.unit(), [r["what"] for r in a10.level.rows][-8:])

    # A save that lies past volume 9's wait, no script waiting for anything: on a level with goals the way on
    # beside the unit is joined, once; with no goals the unit stands
    for goals, there in (([[9], [25]], True), ([], False)):
        w11, a11 = level_world_run(limit=60.0, boxes=boxes, waits=(), kind=DoorWorld, also=None, start=(1.0, 0.0, 1.6),
                                   ways=way({"onwards": {9: (25, 0.0)}, "goals": goals}))
        ended = [n["ended"] for n in a11.level.summary()["way file"]["walked"] if n["volume"] == 25]
        assert ended == (["walked to its end"] if there else []) and (geometry.flat(w11.unit(), (5.0, 0.0)) <= 0.8) == there, (
            goals, ended, w11.unit(), [r["what"] for r in a11.level.rows][-8:])

    # the same for a unit on the last place of the way before it, the next way's first place too low to count as near
    w12, a12 = level_world_run(limit=60.0, boxes=boxes, waits=(), kind=DoorWorld, also=None, start=(1.0, 0.0, 1.6), ways=dict(
        way({"onwards": {9: (25, 0.0)}, "goals": [[9], [25]]}), ways={
            9: [[0.0, 0.0, 0.0], [1.0, 0.0, 0.0]],
            25: [[1.2, 0.0, -0.7], [2.0, -0.5, -0.7], [3.0, -0.5, -0.7], [4.0, 0.0, -0.7], [5.0, 0.0, -0.7]]}))
    assert geometry.flat(w12.unit(), (6.0, 0.0)) <= 0.8, (       # (the frame is the unit's own first place there)
        w12.unit(), [r["what"] for r in a12.level.rows][-8:])

    # one way on leads into the next when that volume has such a line too
    w7, a7 = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=DoorWorld, also=None, ways=dict(
        way({"onwards": {9: (25, 0.0), 25: (26, 0.0)}}), ways={
            25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0]],
            26: [[4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]}))
    ended = [(n["volume"], n["ended"]) for n in a7.level.summary()["way file"]["walked"]]
    assert ended == [(25, "walked to its end"), (26, "walked to its end")] and \
        geometry.flat(w7.unit(), (5.0, 0.0)) <= 0.8, (ended, w7.unit(), [r["what"] for r in a7.level.rows][-8:])

    # Volume 9's box is on a floor that goes 2.0 down and up again in 30 s, low as the unit comes onto it, with a wall at its
    # end until it is up: the way on is joined there and walked off it
    class ArmWorld(DoorWorld):
        came = None

        def settle(self):
            x = self.eye[0]
            if not 0.6 <= x <= 4.5:
                self.eye[2] = 1.6
                return
            self.came = self.t if self.came is None else self.came
            down = 1.0 + self.math.cos(2.0 * self.math.pi * (self.t - self.came) / 30.0)
            self.eye[2] = 1.6 - down
            if down > 0.5:
                self.eye[0] = min(x, 4.3)
    high = dict(boxes)
    high[9] = ((1.0, 0.0, -0.4), 0.0, (1.0, 1.0, 5.0), 0xffff)
    w8, a8 = level_world_run(limit=200.0, boxes=high, waits=(9, "machine", 15), kind=ArmWorld,
                             ways=way({"onwards": {9: (25, 0.0)}}))
    assert [p[0] for p in w8.passed] == [9, "machine", 15] and \
        any("a floor that moves, joined by its flat distance" in r["what"] for r in a8.level.rows), (
            w8.passed, w8.unit(), [r["what"] for r in a8.level.rows][-16:])

    # Past the end of such a chain the stand for the first script, whose machine never moves, ends once another script waits
    # for a volume whose way is beside the unit
    class StuckWorld(StandWorld):
        def read(self):
            if self.waits and self.waits[0] == "machine":
                VolumeWorld.read(self)
                return
            StandWorld.read(self)

        def threads(self):
            return [(0x002a0002, 42, 33, ("call", 33, None, [("value", 5, 15), ("call", 28, None, [])]), 0,
                     [33, 21, 0])] + StandWorld.threads(self)
    chain = dict(way({"onwards": {9: (25, 0.0), 25: (26, 0.0)}}), ways={
        25: [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0]], 26: [[4.0, 0.0, 0.0], [5.0, 0.0, 0.0]],
        15: [[5.5, -0.5, 0.0], [8.0, -3.0, 0.0]]})
    go8 = lambda: level_world_run(limit=160.0, boxes=boxes, waits=(9, "machine"), kind=StuckWorld,
                                  ways=chain)[1].level
    lv8 = go8()
    assert [h["index"] for h in lv8.hops][:2] == [9, 15] and lv8.hops[1]["inside at"] is not None and any(
        "the way on led past that wait to volume 26" in r["what"] for r in lv8.rows), (
            lv8.hops, [r["what"] for r in lv8.rows][-8:])
    with put_back():
        level.LevelAnswer.waits_by_way = lambda self, tests, second, r: []
        lv8 = go8()     # it stands at the chain's end, the first way on not walked a second time
        assert [h["index"] for h in lv8.hops] == [9] and [n["volume"] for n in lv8.summary()["way file"]["walked"]] == [
            25, 26], (lv8.hops, [r["what"] for r in lv8.rows][-8:])

    class SlowWorld(DoorWorld):
        """Volume 9's wait passes only for a unit 8 s in its box."""
        inside_for = 0.0

        def read(self):
            if self.waits and self.waits[0] == 9:
                VolumeWorld.read(self)
                self.inside_for = self.inside_for + self.FRAME if self.inside_box(9) else 0.0
                if self.inside_for >= 8.0:
                    self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            DoorWorld.read(self)
    w4, a4 = level_world_run(limit=400.0, boxes=boxes, waits=(9, "machine", 15), kind=SlowWorld,
                             ways=way({"onwards": {9: (25, 0.0)}}))
    s4 = a4.level.summary()
    gone = [r for r in a4.level.rows if "way on to volume 25 is walked at once" in r["what"]]
    assert [p[0] for p in w4.passed][:1] == [9] and len(gone) == 1 and w4.passed[0][1] > gone[0]["run second"] + 10.0, (
        w4.passed, [r["what"] for r in a4.level.rows][-12:])
    # a wait is seen gone while the way on is still walked (its script reads counted under a push too), and the wait of that
    # way's end gone for
    w6, lv6 = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, fight=True, foe=(3.0, 5.2, 1.0),
                             ways={"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {},
                                   "onwards": {9: (12, 0.0)}, "runs": {12}, "ways": {12: [
                                       [3.0, 2.0, 0.0], [1.0, 2.5, 0.0], [-1.0, 3.5, 0.0], [-3.0, 4.5, 0.0],
                                       [-5.0, 5.5, 0.0], [-6.0, 6.0, 0.0]]}})
    assert [p[0] for p in w6.passed] == [9, 12] and [h["index"] for h in lv6.hops] == [9, 12] and \
        lv6.hops[0]["passed at"] <= w6.passed[0][1] + 12.0 and w6.deaths == 0, (w6.passed, lv6.hops)
    return "volume 9 at %.0f s, the way to 25 walked from %.0f s, volume 15 at %.0f s; without the line: stood; " \
        "with 0 seconds: volume 9 at %.0f s, the way on from %.0f s; a wait not passed by its end: gone for again, " \
        "passed at %.0f s" % (w.passed[0][1], walked[0]["run second"], w.passed[2][1], w3.passed[0][1],
                              walked3[0]["run second"], w4.passed[0][1])


@check
def level_run():
    """A way that is run (a way file's run line): its pushes go on over several places, no fight and no retreat begins on it
    though enemies are near and the unit is hit, every place of it is reached and the unit is there in less time than by the
    same way walked; it begins with a full shield."""
    way = lambda runs: {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "runs": runs,
                        "ways": {12: [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0],
                                      [-1.0, 5.2, 0.0],
                                      [-2.0, 5.2, 0.0], [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]}}
    go = lambda runs, **kw: fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=True,
                                           shield=0.05, body=0.01, ways=way(runs), walk=0.15, **kw)
    w, lv = go({12})
    s = lv.summary()
    n = s["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [9, 12] and n.get("chained", 0) >= 3 and n.get("run from") and \
        n["reached"] >= n["places"] - 1, (w.passed, n)
    while_run = [f for f in s["vitality"]["fights"] if n["run from"][0] <= f["run second"] <= (n["to"] or 1e9)]
    assert not while_run and not s["vitality"]["retreats"] and w.lowest > 0.0 and w.deaths == 0, (while_run, w.lowest)
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "run to 12" in text and "in one push" in text and "the way is run from place" in text, text
    w2, lv2 = go(set())
    n2 = lv2.summary()["way file"]["walked"][0]
    assert not n2.get("chained") and (not w2.passed[1:] or w.passed[1][1] < w2.passed[1][1] - 5.0), (
        w.passed, w2.passed)
    # a place out of sight beside it: gone to with the shield low, the enemy near fought from there, and the way run on once the shield is whole
    cover = dict(way({12}), covers=[{"volume": 12, "box": [-1.5, 1.4, 3.0, 6.0], "places": [[0.6, 3.6, 0.0], [1.4, 2.8, 0.0]]}])
    w3, lv3 = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, fight=True, shield=0.2, body=0.002,
                             foe_shield=0.0, ways=cover, walk=0.15)
    s3 = lv3.summary()["vitality"]
    r3 = [x for x in s3["retreats"] if x.get("cover") == 12]
    assert r3 and [p[0] for p in w3.passed] == [9, 12] and w3.deaths == 0 and any(
        r3[0]["run second"] <= f["run second"] <= (r3[0]["to"] or 1e9) for f in s3["fights"]), (
        s3["retreats"], s3["fights"], w3.passed, w3.deaths)
    return "volume 12 at %.0f s in %d pushes (%d places taken in the same push as the one before), walked: %s in %d; a place " \
        "out of sight gone to at %.0f s, the way run on at %.0f s" % (
            w.passed[1][1], n["pushes"], n["chained"], "%.0f s" % w2.passed[1][1] if w2.passed[1:] else "not in 300 s",
            n2["pushes"], r3[0]["run second"], r3[0]["to"])


@check
def level_dash():
    """A way file's dash line: a run way whose move stick stays over from one push to the next. Every place of it is reached,
    the unit is there in less time than by the same way only run, the stick is let go at the way's end, and no size of a step
    is learnt from it."""
    places = [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
              [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0], [-7.5, 6.6, 0.0], [-9.0, 7.6, 0.0],
              [-10.4, 8.8, 0.0], [-11.6, 10.2, 0.0], [-12.6, 11.8, 0.0]]
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-12.6, 11.8, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    way = lambda dash: {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "runs": {12},
                        "dashes": {12} if dash else set(), "ways": {12: places}}
    go = lambda dash: fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=0.0, fight=True, walk=0.15,
                                     ways=way(dash))
    (w, lv), (w2, lv2) = go(True), go(False)
    s, n, n2 = lv.summary(), lv.summary()["way file"]["walked"][0], lv2.summary()["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [9, 12] == [p[0] for p in w2.passed], (w.passed, w2.passed, n, n2)
    spent = lambda q: q["to"] - q["run from"][0]
    assert n.get("dashed", 0) >= 3 and not n2.get("dashed") and n["reached"] >= n["places"] - 1 and \
        spent(n) < spent(n2) - 1.0, (n, n2)
    assert not lv.left_on and w.sticks["left"] == (0.0, 0.0), w.sticks
    assert s["way file"]["dashes"] == [12] and "dash to 12" in "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    folder = os.path.join(HERE, "..", "..", "build", "winplay")
    os.makedirs(folder, exist_ok=True)
    with tempfile.NamedTemporaryFile("w", dir=folder, suffix=".txt") as f:
        f.write("way 12: 1 2 0, 2 3 0\ndash 12\nrest 12 2 3 0\nway 9: 0 0 0, 1 1 0\nrun 9\n")
        f.flush()
        got = way_files.read_ways(f.name)
    assert got["dashes"] == {12} and got["runs"] == {9, 12} and got["rests"] == {12: [[2.0, 3.0, 0.0]]}, got
    # a place to rest at (its rest line): hit on the way there, the unit stands at it with the stick let go until its
    # shield is whole, and dashes on
    w3, lv3 = fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=True,
                             walk=0.15, foe=(-3.0, 7.4, 1.0), reach=6.4, shield=0.4, body=0.02,
                             ways=dict(way(True), rests={12: [[-10.4, 8.8, 0.0]]}))
    n3 = lv3.summary()["way file"]["walked"][0]
    assert [p[0] for p in w3.passed] == [9, 12] and w3.deaths == 0 and len(n3.get("rested") or []) == 1 and \
        n3["rested"][0][1] - n3["rested"][0][0] > 1.0 and n3["rested"][0][2] == 12 and n3["dashed"] >= 3, (w3.passed, n3)
    text = "\n".join(player_report.level_text(dict(lv3.summary(), rows=lv3.rows)))
    assert "a rest at place 12 of the way" in text and "rests on the way to 12" in text, text
    # struck where it rests, it goes on at once, not after WAY_RUN_REST seconds of it
    w4, lv4 = fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=False, retreat=False,
                             walk=0.15, foe=(-3.0, 7.4, 1.0), reach=8.2, shield=0.09, body=0.02,
                             ways=dict(way(True), rests={12: [[-10.4, 8.8, 0.0]]}))
    n4 = lv4.summary()["way file"]["walked"][0]
    assert [p[0] for p in w4.passed] == [9, 12] and n4.get("struck at rest") == 1 and len(n4["rested"]) == 1 and \
        n4["rested"][0][1] - n4["rested"][0][0] < 4.0, (w4.passed, n4)
    return "%d places in %.1f s with the stick kept over (%d pushes), %.1f s only run (%d pushes); a rest of %.1f s, one of %.1f s " \
        "where the unit was struck" % (n["places"], spent(n), n["pushes"], spent(n2), n2["pushes"], n3["rested"][0][1] - n3["rested"][0][0],
                                       n4["rested"][0][1] - n4["rested"][0][0])


@check
def level_look_walk():
    """A walk steered by the look's own record. Where a picture comes only each 0.8 s, a push is judged as soon as it is over
    and not two pictures later, with the camera still behind; and a view turned since the last picture does not send the unit
    the wrong way. Without the record, or with --camera-walk, the walk goes by the camera."""
    class LateWorld(LevelWorld):
        """LevelWorld whose camera is a picture's, one each LATE seconds; at TURNED seconds the view is turned by 90 degrees
        between two."""
        late, record = 0.8, True
        picture, turned = None, 31.0

        def read(self):
            LevelWorld.read(self)
            if self.turned is not None and self.t >= self.turned:
                self.turned, self.yaw = None, geometry.off(0.0, self.yaw + 90.0)
            if self.picture is None or self.t - self.picture[0] >= self.late - 1e-6:
                self.picture = (self.t, LevelWorld.values(self)[:2])

        def values(self):
            got = list(LevelWorld.values(self))
            got[0], got[1] = [list(q) for q in self.picture[1]]
            return got
    boxes = {9: ((9.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-6.0, 6.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    value, begin = LevelWatcher.value, level.LevelAnswer.__init__

    def looked(self, spec):
        if spec[0] == aim.LOOK_FACING:
            return [self.world.math.radians(self.world.yaw), self.world.math.radians(self.world.pitch)] \
                if self.world.record else None
        return value(self, spec)

    def go(record=True, look=True):
        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.look_walk = look
        LateWorld.record = record
        with put_back(DeviceWorld, LevelWatcher):
            LevelWatcher.value, level.LevelAnswer.__init__ = looked, noted
            DeviceWorld.FRAME = 0.1
            w, a = level_world_run(kind=LateWorld, boxes=boxes, limit=400.0, walk=0.2)
        a.level.summary()
        return w, a.level
    w, lv = go()
    w2, lv2 = go(record=False)
    w3, lv3 = go(look=False)
    took = [x.passed[1][1] - 20.0 for x in (w, w2, w3)]
    assert [p[0] for p in w.passed] == [9, 12] and lv.by_look and not lv2.by_look and not lv3.by_look and \
        took[1] == took[2] and took[0] < 0.85 * took[1], (took, w.passed, w2.passed, w3.passed)
    # nobody near: several places of a way in one push, though it is not one that is run
    def told(record):
        LateWorld.record, LateWorld.turned = record, None
        with put_back(LevelWatcher):
            LevelWatcher.value = looked
            w, lv = fire_world_run(watcher=UnitWatcher, kind=type("LateFire", (FireWorld,), {"record": record}), foe_until=0.0, walk=0.2,
                                   ways={"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {},
                                         "avoid": {}, "ways": {12: [[3.0 - k, 2.0 + 0.5 * k, 0.0] for k in range(1, 9)]}})
        assert [p[0] for p in w.passed] == [9, 12], w.passed
        return w.passed[1][1], sum(1 for r in lv.rows if "in one push" in r["what"])
    (at, chained), (at2, chained2) = told(True), told(False)
    assert chained and not chained2 and at < at2, (at, chained, at2, chained2)
    # (none on a planned way: it goes close by edges, and a push over several places ends where the load lets it)
    begin = level.LevelAnswer.begin_way

    def planned(self, *args, **kw):
        begin(self, *args, **kw)
        if self.kept is not None:
            self.kept["planned"] = True
    with put_back():
        level.LevelAnswer.begin_way = planned
        assert told(True)[1] == 0
    assert geometry.turned_to([0.6, 0.0, 0.8], 90.0)[2] == 0.8 and abs(geometry.turned_to([0.6, 0.0, 0.8], 90.0)[1] - 0.6) < 1e-9
    return "both volumes in %.0f s by the look, %.0f s by the camera, a picture each 0.8 s; %d pushes over several places " \
        "with nobody near" % (took[0], took[1], chained)


@check
def level_other_way():
    """A way file's "or" line: one door of two opens, by chance. At the first way's door, which stays shut, the unit takes
    the file's other way to the volume; without the line it does not get there."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.2, 0.0, 0.0], [3.5, 0.0, 0.0], [5.2, 0.0, 0.0], [7.0, 0.0, 0.0]]},
            "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
    worlds, flags = [], {}
    other = [[2.2, 0.0, 0.0], [2.4, -3.0, 0.0], [5.5, -3.0, 0.0], [6.0, -1.0, 0.0], [7.0, 0.0, 0.0]]

    def read_doors(self, second):
        u = worlds[-1].unit()
        self.doors_near = {5: {"index": 5, "second": second, "centre": [4.0, 0.0, u[2] + 0.3], "away": geometry.flat(u, (4.0, 0.0)),
                               "radius": 1.5, "open": 0.0, "state": "shut", "flags": 0, "front": True, "others": 0}}
        self.door_states = {5: "shut"}
        if flags:
            self.door_states[6] = "shut"
            self.door_places = {5: [4.0, 0.0, u[2] + 0.3], 6: [4.0, -3.0, u[2] + 0.3]}
            self.door_held = dict((idx, bool(f & doors.DOOR_NOT_ITSELF)) for idx, f in flags.items())
        return self.doors_near

    class World(WallWorld):
        def __init__(self, *args, **kw):
            worlds.append(self)
            WallWorld.__init__(self, *args, **kw)
    got = []
    with put_back():
        level.LevelAnswer.read_doors = read_doors
        for more in ({"ors": {9: [list(other)]}}, {}):
            got.append(level_world_run(limit=240.0, boxes=boxes, waits=(9,), kind=World, cell=0, fine=0, walls=(
                ((4.0, -1.5), (4.0, 30.0)),), ways=dict(ways, ways={9: list(ways["ways"][9])}, **more)))
    (w, a), (x, b) = got
    s = a.level.summary()
    assert [q[0] for q in w.passed] == [9] and s["other ways"] == {"9": 1}, (w.passed, s["other ways"], [q["what"] for q in a.level.rows][-12:])
    assert "The way to volume 9 was changed for another of the file's at a shut door, 1 time" in "\n".join(
        player_report.level_text(dict(s, rows=a.level.rows)))
    assert not x.passed, x.passed
    # a door that opens for nobody who comes near: the other way from the start, with no stand at it
    flags.update({5: doors.DOOR_NOT_ITSELF, 6: 0})
    with put_back():
        level.LevelAnswer.read_doors = read_doors
        for both in (0, doors.DOOR_NOT_ITSELF):
            flags[6] = both
            got.append(level_world_run(limit=240.0, boxes=boxes, waits=(9,), kind=World, cell=0, fine=0, walls=(
                ((4.0, -1.5), (4.0, 30.0)),), ways=dict(ways, ways={9: list(ways["ways"][9])}, ors={
                    # (it begins past the first way's door, for a unit that turns back from there)
                    9: [[[5.2, 0.0, 0.0], [3.5, 0.0, 0.0]] + other]})))
    (y, c), (z, d) = got[2:]
    assert [q[0] for q in y.passed] == [9] and y.passed[0][1] < w.passed[0][1] - 20.0 and not c.level.other_ways and any(
        "does not open by itself: another of the file's ways" in q["what"] for q in c.level.rows), (
            y.passed, w.passed, [q["what"] for q in c.level.rows][-12:])
    assert not any("does not open by itself" in q["what"] for q in d.level.rows)
    return "passed at %.0f s by the other way, at %.0f s where the first way's door opens for nobody; without the line not in " \
        "240 s" % (w.passed[0][1], y.passed[0][1])


@check
def level_carried():
    """A box placed on an object is where the object's node has it now, as the game works it out; it is gone for only while
    it stands, the walk to it ends when it moves off, and one whose object is not in the level is left alone."""
    import struct
    names, tags, scenario = 0x10000, 0x20000, 0x30000
    volumes, model, nodes, thing, definition = 0x40000, 0x50000, 0x60000, 0x70000, 0x80000

    class CarrierWatcher(LevelWatcher):
        """Volume 9's box in the frame of node 1 of object 7, which the level names 102."""
        base = image.IMAGE_BASE

        def __init__(self, world):
            LevelWatcher.__init__(self, world)
            self.addresses = {"g_object_indices_by_name": 0x1000, "g_tag_instances": 0x1004, "g_scenario": 0x1008}

        def object_address(self, handle):
            return thing if handle & 0xffff == 7 else None

        def read_at(self, address, size):
            w = self.world
            known = {0x1000: ("<I", names), 0x1004: ("<I", tags), 0x1008: ("<I", scenario),
                     scenario + 0x10c: ("<I", volumes), volumes + 0x44 * 9 + 8: ("<i", 0x1234),
                     names + 4 * 102: ("<i", 0x120007), names + 4 * 103: ("<i", -1),
                     thing: ("<I", 0xe1230005), thing + 0x116: ("<h", 0x200),
                     tags + 16 * 5 + 8: ("<I", definition), definition + 0x38: ("<i", 0x770006),
                     tags + 16 * 6 + 8: ("<I", model), model + 0x78: ("<i", 2), model + 0x7c: ("<I", nodes),
                     nodes: ("<i", 0x99), nodes + 0x5c: ("<i", 0x1234)}
            if address in known:
                raw = struct.pack(*known[address])
                return raw if len(raw) == size else None
            if address == thing + 0x200 + 0x34 and size == 0x34:
                # half the size again, turned a quarter to the left
                return struct.pack("<13f", 1.5, 0, 1, 0, -1, 0, 0, 0, 0, 1, *w.carrier())
            return None

    class CarrierWorld(LevelWorld):
        """The object goes along x, stands from 40 to 55 s, goes on, and stands for good from 70 s."""
        watcher_class = CarrierWatcher

        def carrier(self):
            t = self.t
            return [52.0 - min(t, 40.0) - (0.6 * (min(t, 70.0) - 55.0) if t > 55.0 else 0.0), 1.0, 0.0]

        def inside_box(self, k):
            if k != 9:
                return LevelWorld.inside_box(self, k)
            x, y, _ = self.carrier()
            u = self.unit()
            return abs(u[0] - x - 0.25) < 0.5 and abs(u[1] - y + 0.25) < 0.5

    # its middle 0.25 to each side of the node (the game scales the box's place, not its extents)
    carried = {9: ((0.0, 0.0, 0.5), 0.0, (1.0, 1.0, 2.0), 102), 12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    w, a = level_world_run(kind=CarrierWorld, boxes=carried, waits=(9, 12), limit=260.0)
    gone, b = level_world_run(kind=CarrierWorld, boxes={9: carried[9][:3] + (103,), 12: carried[12]}, waits=(9, 12),
                              limit=80.0)
    told = [r["what"] for r in a.level.rows]
    first = [r for r in a.level.rows if "is carried by object 7" in r["what"]]
    assert [r["what"].endswith("it stands") for r in first][:4] == [False, True, False, True], [r["what"] for r in first]
    assert [t for t in told if "moved off with object 7: the walk to it ends" in t], told[:60]
    assert [k for k, _ in w.passed] == [9, 12] and w.passed[0][1] > 70.0, w.passed
    alone = [r["what"] for r in b.level.rows if "placed on an object (its object name 103): left alone" in r["what"]]
    assert alone and not gone.passed, (alone, gone.passed)
    box = carriers.carried_box(CarrierWatcher(w), 9, {"volume object": 102, "volume position": [1.0, 0.0, 0.0],
                                                 "volume forward": [1.0, 0.0, 0.0], "volume up": [0.0, 0.0, 1.0]})
    at = w.carrier()
    assert [round(c, 4) for c in box["volume position"]] == [round(at[0], 4), round(at[1] + 1.5, 4), 0.0] and \
        box["volume forward"] == [0.0, 1.0, 0.0] and box["volume up"] == [0.0, 0.0, 1.0] and \
        box["carried by"] == 7, box
    return "stood from %.0f, moved off, stood again; passed at %.0f s; one with no object left alone" % (
        [r["run second"] for r in first if r["what"].endswith("it stands")][0], w.passed[0][1])


@check
def level_holes():
    """A way file's "hole" line: a push of any kind that would lead over the hole is turned to pass by its rim. A way whose
    leg crosses the hole is walked round it to the next volume, where without the line, or with the hole on another floor,
    the unit walks straight over the place; a unit on the rim is turned away from the middle, not on to it."""
    class HoleWorld(BackWorld):
        """Notes how near the unit came to the hole's middle."""
        nearest = 99.0

        def read(self):
            BackWorld.read(self)
            self.nearest = min(self.nearest, geometry.flat(self.unit(), (0.5, 3.0)))
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-2.0, 4.0, 0.8), 0.0, (1.2, 0.8, 2.0), 0xffff)}
    got = {}
    for name, holes in (("line", [(0.5, 3.0, 0.0, 0.8)]), ("none", []), ("other floor", [(0.5, 3.0, 5.0, 0.8)])):
        w, a = level_world_run(limit=300.0, boxes=boxes, kind=HoleWorld, cell=0.0, ways={
            "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "holes": holes,
            "ways": {12: [[2.5, 2.5, 0.0], [-1.5, 3.5, 0.0], [-2.0, 4.0, 0.0]]}})
        assert [p[0] for p in w.passed] == [9, 12], (name, w.passed, [r["what"] for r in a.level.rows][-8:])
        got[name] = (w.nearest, a.level.holes_passed, w.passed[-1][1])
    assert got["line"][0] >= 0.7 and got["line"][1] >= 1 and all(got[k][0] < 0.4 and not got[k][1] for k in (
        "none", "other floor")), got
    lv = a.level
    lv.ways["holes"] = [(0.5, 3.0, 0.0, 0.8)]
    here = {"unit centre": [0.0, 3.0, 1.0], "direction": [1.0, 0.0, 0.0]}      # (0.5 from the middle, facing it)
    steps, note = lv.past_holes(here, [("stick", ["left", "0.00", "1.00"]), ("stick", ["left", "0", "0"], "+4r")], "a push", 4)
    assert abs(float(steps[0][1][1])) > 0.99 and abs(float(steps[0][1][2])) < 0.01 and "turned 90 degrees" in note and \
        len(steps) == 2, (steps, note)
    away = [("stick", ["left", "0.00", "-1.00"]), ("stick", ["left", "0", "0"], "+4r")]
    assert lv.past_holes(here, away, "a push", 4) == (away, "a push")
    # beside an edge a push that gained nothing jumps only at a place that is higher (a jump on to a window's sill took units out)
    level_ways = lv.ways
    lv.passed.append((0, 12, 0.0))
    for edges, up, want in (((), 0.0, True), ((12,), 0.0, False), ((12,), 0.1, False), ((12,), 0.5, True), ((9,), 0.0, True)):
        lv.ways, lv.target, lv.kept = dict(level_ways, edges=set(edges)), None, None
        assert lv.blind_jump([0.0, 3.0, 1.0], [1.0, 3.0, 1.0 + up]) is want, (edges, up)
    lv.ways = level_ways
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nstart 0 0 1.6 0\nhole 1 2 3 0.5\nhole 4 5 6 1\n")
        assert way_files.read_ways(path)["holes"] == [(1.0, 2.0, 3.0, 0.5), (4.0, 5.0, 6.0, 1.0)]
    return "past the hole's middle at %.2f with the line, at %.2f without; %d pushes turned; volume 12 at %.0f and %.0f s" % (
        got["line"][0], got["none"][0], got["line"][1], got["line"][2], got["none"][2])


@check
def level_go_back():
    """A unit that fell off a way to a floor no way leads up from, or that does not get on, goes back to the level's own
    checkpoint by the game's save and quit, counted in the report with no set back and no copy; three times in a row from one
    checkpoint at most; not with --no-go-back."""
    class PitWorld(SaveWorld):
        """SaveWorld with a pit across the way from 9 to 12: the unit falls into it FALLS times, 9 deep, and only the
        checkpoint, where 9 was passed, gets it out."""
        falls, deep, fell, save = 1, 9.0, 0, None

        def read(self):
            was = list(self.eye)
            left = self.left_at is not None
            SaveWorld.read(self)
            if self.passed and self.save is None:
                self.save = list(self.eye), self.game_time()
            if left and self.left_at is None:
                self.eye, self.base = list(self.save[0]), self.t - self.save[1] / 30.0
            elif self.pit(was):
                if not self.pit(self.eye):
                    self.eye = was
            elif self.fell < self.falls and self.passed and geometry.flat(self.eye, (0.0, 4.0)) <= 0.8:
                self.fell += 1
                self.eye[2] -= self.deep

        def pit(self, q):
            return q[2] < 0.0 and geometry.flat(q, (0.0, 4.0)) <= 1.2

    def go(limit=400.0, on=True, **world):
        copies, begin = [], level.LevelAnswer.__init__

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.stuck_on, self.keep_saves = on, lambda v: copies.append(v) or ("stand-in", 1)
        for k, v in dict({"falls": 1, "deep": 9.0}, **world).items():
            setattr(PitWorld, k, v)
        with put_back():
            level.LevelAnswer.__init__ = noted
            w, a = level_world_run(limit=limit, kind=PitWorld, cell=0.0, ways={
                "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {},
                "ways": {12: [[2.0, 3.0, 0.0], [1.0, 3.5, 0.0], [0.0, 4.0, 0.0], [-1.0, 4.0, 0.0], [-2.0, 4.0, 0.0]]}},
                boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                       12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)})
        return w, a.level, a.level.summary(), copies
    w, lv, s, copies = go()
    back = [n for n in s["saves"] if n.get("back")]
    assert w.fell == 1 and [p[0] for p in w.passed][-1] == 12 and len(back) == 1 and "dropped" in back[0]["back"] and \
        not s["set back"] and not copies and back[0]["kept as"] is None, (w.fell, w.passed, back, s["set back"], copies)
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "back to the level's own checkpoint, stuck: 1 time" in text and "no way leads up again" in text, text
    # a hole that is no fall (0.5 deep), left by nothing but the checkpoint: the clock finds it
    w2, _, s2, _ = go(deep=1.7, limit=600.0)
    back2 = [n for n in s2["saves"] if n.get("back")]
    assert [p[0] for p in w2.passed][-1] == 12 and len(back2) == 1 and "did not get on" in back2[0]["back"], (w2.passed, back2)
    w3, _, s3, _ = go(falls=99, limit=700.0)
    assert len([n for n in s3["saves"] if n.get("back")]) == progress.STUCK_BACKS and w3.fell >= progress.STUCK_BACKS and \
        [p[0] for p in w3.passed] == [9], (s3["saves"], w3.fell, w3.passed)
    w4, _, s4, _ = go(on=False)
    assert not s4["saves"] and [p[0] for p in w4.passed] == [9], (s4["saves"], w4.passed)
    # a drop with a wait passed after it led on: forgotten, not gone back for (the third level's last way ends in one)
    fell = {"second": 0.0, "height": 9.0, "volume": 12}
    lv.stuck_on, lv.saving, lv.stuck_tries, lv.kept, lv.planned, lv.gain_at = True, None, 0, None, None, 100.0
    lv.hop = lv.hop or {}
    for passed, want in ((len(lv.passed), True), (len(lv.passed) - 1, False)):
        lv.dropped = dict(fell, passed=passed)
        why = lv.stuck({"unit centre": [0.0, 0.0, 0.0]}, 100.0)
        assert ("dropped 9.0" in why) if want else (why is None and lv.dropped is None), (passed, why, lv.dropped)
    # in a stand, its wait passed, a fall is gone back for too, but the clock alone is not
    lv.hop, lv.stand_for, lv.dropped = None, [40, 90.0], dict(fell, passed=len(lv.passed))
    assert "dropped 9.0" in lv.stuck({"unit centre": [0.0, 0.0, 0.0]}, 100.0)
    lv.dropped = None
    assert lv.stuck({"unit centre": [0.0, 0.0, 9.0]}, 1000.0) is None
    return "fell at %.0f s, on again at %.0f s, 12 passed at %.0f s; a hole found by the clock at %.0f s; %d times at most" % (
        back[0]["run second"], back[0]["went on at"], w.passed[-1][1], back2[0]["run second"], progress.STUCK_BACKS)
