"""port/winplay/tests/test_goals.py checks how a way file orders the script waits that the player follows.
Start with goal_run for ordered goals and after_run for waits that must start later. level_way_of_each
checks how the player selects and rereads the file for a level. The last checks cover waits the player
has already passed."""

import math
import os

from winplay import geometry
from winplay.player import choosing, common, level, way_files
from winplay.tests.support import capture, check, put_back, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.worlds import DEFAULT_BOXES, last_rows, level_report_text, stand_in_ways
from winplay.tests.level_worlds import LevelWorld, StandWorld, StructureWorld, level_world_run, still_answer
from winplay.tests.fight_worlds import FightWatcher, SquadWorld, at_east, fire_world_run, quiet_answer


GOAL_BOXES = {9: DEFAULT_BOXES[9], 7: ((1.5, -1.0, 0.8), 0.0, (0.6, 0.6, 2.0), common.VOLUME_NONE),
              12: DEFAULT_BOXES[12]}
FURTHER = ((3.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)       # (center, turn, extents, object) of a volume a check adds


def way_text(text, name="ways.txt"):
    """Writes text to a temporary way file and returns the parsed contents. The file is gone on return."""
    with scratch_folder() as d:
        path = os.path.join(d, name)
        with open(path, "w") as f:
            f.write(text)
        return way_files.read_ways(path)


def goal_run(goals, boxes=None, limit=200.0, **kw):
    """Run the level player with the given goals and return the world, the level answer and the volume
    indices the player pursues in order. The goals argument can include more way file lines after the
    goals line. Entries in boxes add to or replace entries in GOAL_BOXES."""
    ways = way_text("level 30\nstart 0 0 1.6 0\ngoals %s\n" % goals)
    w, a = level_world_run(limit=limit, boxes={**GOAL_BOXES, **(boxes or {})}, ways=ways, **kw)
    return w, a.level, [h["index"] for h in a.level.summary()["hops"]]


@check
def way_goals_lines():
    """Check how the parser reads groups of volumes, structure goals and files with no goals.
    An invalid goals line must give the file name and line number."""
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
def goal_rank_limits():
    """Check which waits remain after the player passes one alternative in a group.
    Earlier goals marked "once" are complete. The other alternative remains available.
    Check the script globals in an "over" rule only for a volume a script requests.
    Keep the remaining waits in their original order."""
    lv = still_answer()
    lv.ways = {"goals": [[1], [2, 3], [4]], "once": {1, 2, 3}, "overs": {4: {"tests": 4}, 5: {"tests": 5}}}
    checked = []

    def check_globals(tests):
        """Record which tests the player asks about and let them all pass."""
        checked.append(tests)
        return True

    lv.globals_hold = check_globals
    waits = [(6, 4), (7, 1), (8, 3), (9, 2), (10, 3)]
    assert lv.goal_waits(waits) == waits[1:] and checked == [4]
    lv.passed = [(9, 2)]
    assert lv.goal_waits(waits) == [(8, 3), (10, 3)] and checked == [4, 4]


@check
def deferred_waits():
    """A deferred goal excludes its peers and all later ranks, regardless of input order."""
    lv = still_answer()
    lv.ways = {"goals": [[1], [2, 3], [4], [5]]}
    lv.too_early = lambda script, vol, second: vol in (2, 5)
    waits = [choosing.Wanted(rank, 7, v, None) for rank, v in [(4, 5), (1, 1), (2, 3), (2, 2), (3, 4)]]
    assert lv.not_too_early(waits, 0.0, {}) == ([waits[1]], [waits[0], waits[3]])


@check
def way_distance_limits():
    """Check how the distance from the unit to a way in the way file is measured.
    A place of the way more than WAY_HIGH above the unit does not count. A way with no other place is infinitely far.
    The unit can still join a way at a place exactly WAY_JOIN away and exactly WAY_HIGH up."""
    lv = still_answer()
    lv.frame = ([0, 0, 0], 0.0)
    lv.ways = {"ways": {1: [[0, 0, 2], [common.WAY_JOIN, 0, common.WAY_HIGH]], 2: [[0, 0, 2]]}}
    here = (0, 0, 0)
    assert lv.way_near(1, None, here) == common.WAY_JOIN and lv.way_near(1, None, (-1, 0, 0)) is None
    assert lv.way_distance(2, here) == lv.way_distance(3, here) == math.inf


@check
def level_goals():
    """Check which volumes the player goes for with goals and without.
    With goals it goes only for their volumes, in their order, and on to the next as soon as its script asks. Any one
    volume of a group will do. Without goals it goes for the nearest volume the scripts wait for, and stands at one that
    never passes."""
    boxes, waits = {20: FURTHER}, dict(also=(42, 7))        # (the nearer wait, script 42's, never passes)
    w, lv, went = goal_run("9/20 12", boxes, **waits)
    assert w.passed_waits() == [9, 12] and went == [9, 12], (w.passed, went)
    w2, a2 = level_world_run(limit=200.0, boxes=GOAL_BOXES, ways=dict(lv.ways, goals=[]), **waits)
    went2 = [h["index"] for h in a2.level.summary()["hops"]]
    assert not w2.passed and went2 == [7], (w2.passed, went2)
    return "9 then 12 at %.0f and %.0f s past a nearer wait that never passes" % (w.passed[0][1], w.passed[1][1])


@check
def level_way_of_each():
    """Of two way files the one that names the level's count of trigger volumes is used, with its own start frame, and keeps
    its place among them when it is read again; one whose level is not there stays unused. Two for one level are refused."""
    # Import here so test_view registers its checks in the runner's file order.
    from winplay.tests.test_view import read_settings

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
            settings = read_settings(out)
            assert settings["answer_level"]["way"] == "first.txt, second.txt", settings
            status, out, err = capture(stage.argv(*base, paths[0]), stage.env())
            assert status != 0 and "no two the same" in err, err


@check
def level_goals_structure():
    """Check how the player reaches a goal that asks for another structure, the part of a level that is loaded.
    It goes for the change in the goal's turn, between the volumes. The level's own table has a row (volume, from, to) for
    each change. Where two volumes bring the same structure, the goal can name one of them. Only a goal that names its
    volume stays done after a later goal."""
    run = lambda goals, table: goal_run(goals, {3: FURTHER}, 300.0, waits=(9, 12), kind=StructureWorld, table=table)
    w, _, went = run("9 s1 12", ((7, 0, 5), (3, 0, 1)))
    assert went == [9, 3, 12] and w.now == 1, (went, w.now)
    for goals, by in (("9 s1/3 12", 3), ("9 s1 12", 7)):
        _, lv, went = run(goals, ((7, 0, 1), (3, 0, 1)))
        lv.structure_now = lambda: 0
        assert went == [9, by, 12] and (lv.goal_change([]) is None) == (by == 3), (goals, went, lv.goal_change([]))


@check
def level_goal_too_early():
    """Check that the player keeps goals in order when the next goal has to wait.
    If a script requests that goal before its "after" rule allows it, the player skips no goal to pursue
    a later request. It does not stop to wait for the previous script or another volume.
    If no script requests an intermediate goal, the player counts it as complete when already inside
    its box. Otherwise the player waits for a request."""
    long = dict(waits=(9, "machine", 15), also=(42, 12), kind=StandWorld, seconds=170.0, stay=99.0)
    w, lv, went = goal_run("9 12\nafter 12  global 3 not 0  most 60", {15: GOAL_BOXES[7]}, 180.0, **long)
    note, stood = lv.earlies[0], [(s["from"], s["to"]) for s in lv.stands]
    assert went == [9, 12] and note["volume"] == 12 and 60.0 <= note["to"] - note["from"] <= 65.0 and \
        lv.hops[1]["read at"] <= note["to"] + 5.0 and all(b is not None and b - f < 10.0 for f, b in stood), (
            w.passed, note, stood, lv.hops)
    _, _, went = goal_run("9 12 15\nafter 12  global 3 not 0  most 90", {15: FURTHER}, 260.0, waits=(9, 15), also=(42, 12))
    assert went[:2] == [9, 12], went
    for x, inside in ((2.0, True), (12.0, False)):
        boxes = {15: GOAL_BOXES[7], 13: ((x, 1.0, 0.3), 0.0, (3.0, 3.0, 3.0), common.VOLUME_NONE)}
        _, lv, went = goal_run("9 13 12", boxes, 120.0, **long)
        said = any("stands in volume 13, and no script asks for it" in r["what"] for r in lv.rows)
        assert went == ([9, 12] if inside else [9]) and said == inside, (x, went, last_rows(lv, 6))
    return "gone for %.0f s after it was asked for" % (note["to"] - note["from"])


@check
def level_saved_wait():
    """Check how the player recognizes a wait that a save already passed.
    The run starts or resumes inside volume 9 after its script moves on to waiting for a squad to die.
    The player counts volume 9 as passed and follows its "onward" route. The squad moves into range
    near the end of that route. Once the squad dies, the player continues to the next volume.
    The player cannot infer a pass outside the box, without the "onward" line or while a script still
    waits for the volume."""
    class BehindWorld(SquadWorld):
        """The squad behind a door stays far away until the player's unit comes within 0.8 of the way's end."""

        def __init__(self, start, boxes, waits, *, place, **world):
            SquadWorld.__init__(self, start, boxes, waits, **world)
            self.waits, self.opened, self.behind = [12], None, None
            self.eye[:2] = place

        def read(self):
            if self.opened is None:
                self.behind = self.behind or self.foe
                self.foe = [60.0, 60.0, 1.0]
                if geometry.flat(self.unit(), (0.5, 4.5)) <= 0.8:
                    self.opened, self.foe = self.t, self.behind
            SquadWorld.read(self)

    def go(place, rules={9: (25, 20.0)}):
        routes = {25: [[3.0, 2.5, 0.0], [2.0, 3.5, 0.0], [0.5, 4.5, 0.0]]}
        ways = stand_in_ways(routes, start=(0.0, 0.0, 1.0, 0.0), onwards=rules)
        return fire_world_run(watcher=FightWatcher, kind=BehindWorld, place=place,
                              foe_until=1e9, fight=True, foe=(0.0, 7.5, 1.0),
                              foe_shield=0.0, shield=0.0, limit=260.0, ways=ways)
    w, lv = go([3.0, 2.0])
    told = [r for r in lv.rows if "the save had passed that wait" in r["what"]]
    assert len(told) == 1 and "in volume 9's box" in told[0]["what"] and w.opened is not None and \
        w.foe_gone is not None and w.passed_waits() == [12] and lv.summary()["stands"][0]["onward"] == 25, (
            told, w.opened, w.foe_gone, w.passed, last_rows(lv))
    for place, rules in (([0.0, 0.0], {9: (25, 20.0)}), ([3.0, 2.0], {})):
        w2, lv2 = go(place, rules)
        assert w2.opened is None and not w2.passed and not [r for r in lv2.rows if "had passed" in r["what"]], (
            place, rules, w2.opened, w2.passed)
    return "counted at %.0f s, the way on walked, the squad there from %.0f s and gone at %.0f s, volume 12 at %.0f s" % (
        told[0]["run second"], w.opened, w.foe_gone, w.passed[0][1])


class LateWorld(LevelWorld):
    """A LevelWorld whose script global 3 is set at 110 s."""
    script_globals = {3: lambda t: 1 if t >= 110.0 else 0}


AFTER_BOXES = {9: DEFAULT_BOXES[9], 12: ((0.5, -1.5, 0.8), 0.0, (0.4, 0.4, 2.0), common.VOLUME_NONE),
               15: ((3.0, -2.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)}


def after_run(limit=200.0, most=300.0, kind=LateWorld, **more):
    """Run a level with script waits for volume 9 and the nearer volume 12. Return the world, the level
    answer and its summary. The wait for 12 never passes. The "after" rule delays pursuit of 12 until
    global 3 becomes nonzero or most seconds pass. Set most to None to run without a way file.
    The arguments in more add entries to the way file. Without a way file they are ignored."""
    ways = None
    if most is not None:
        ways = stand_in_ways({}, afters={12: {"tests": [(3, "not", 0)], "most": most}})
        ways.update(more)
    w, a = level_world_run(limit=limit, boxes=AFTER_BOXES, waits=(9,), kind=kind, ways=ways, also=(42, 12))
    return w, a.level, a.level.summary()


class MovingStart(LateWorld):
    """Keep turning the unit's view until after the player gives up waiting for its start."""
    def settle(self):
        if self.t < 33:
            self.yaw += 1


@check
def level_start_samples():
    """Read either position at the start, halfway to the deadline and on it.
    Only the most recent position matters while the player is still waiting."""
    pending, seen = [()], set()
    for path in pending:
        for position in (0, 1):
            steps = (*path, position)
            lv = quiet_answer()
            lv.ways = stand_in_ways({}, uses={9: [[1, 0, 0]]}, looks={9: [1, 0, 0]})
            lv.index = 9
            for i, x in enumerate(steps):
                second = i * level.FRAME_WAIT / 2
                reading = dict(at_east(x), second=second)
                waiting = lv.no_frame_yet(second, reading)
            settled = len(steps) > 1 and position == path[-1]
            assert (lv.frame is not None) == settled and waiting == (not settled and len(steps) < 3), steps
            if lv.frame_over:
                args = None, None, second, second, reading
                try:
                    assert not lv.use_step(*args) and not lv.look_there(*args, [9])
                except Exception as error:
                    raise AssertionError(f"no starting frame after positions {steps}") from error
            key = second, position
            if waiting and key not in seen:
                seen.add(key)
                pending.append(steps)


@check
def level_unsettled_use():
    """A switch without a known position cannot interrupt a walk."""
    _, lv, _ = after_run(45, kind=MovingStart, uses={9: [[1, 0, 0]]})
    assert lv.frame_over and lv.frame is None and lv.problem is None, lv.problem


@check
def level_unsettled_look():
    """An after wait with no starting frame cannot aim at a point in that frame."""
    ways = stand_in_ways({}, looks={12: [1, 0, 0]}, afters={12: {"tests": [(3, "not", 0)], "most": 90}})
    _, answer = level_world_run(limit=45, boxes=AFTER_BOXES, waits=(12,), kind=MovingStart, ways=ways)
    lv = answer.level
    assert lv.frame_over and lv.frame is None and lv.problem is None, lv.problem


@check
def level_after():
    """Check that an "after" rule delays pursuit of a volume even when its box is the nearest.
    The player can pursue other waits during the delay. A hold would stop those too.
    The delay ends when the script globals meet the condition or the time limit expires.
    Without the rule the player goes to the nearer volume first."""
    w, lv, s = after_run()
    early, hops = s["way file"]["too early"], s["hops"]
    assert [h["index"] for h in hops] == [9, 12] and w.passed and w.passed[0][1] < 100.0 and \
        hops[1]["read at"] >= 109.0 and len(early) == 1 and early[0]["volume"] == 12 and \
        109.0 <= early[0]["to"] <= 116.0 and early[0]["why"] == "its globals read as asked", (w.passed, early, hops)
    text = level_report_text(s, lv.rows)
    assert "Script 42's wait for volume 12 too early (global 3 not 0; 300 s at most)" in text, text
    over = after_run(most=50.0)[2]["way file"]["too early"][0]
    assert over["to"] - over["from"] >= 50.0 and over["to"] < 105.0 and "waited" in over["why"], over
    assert after_run(most=None)[2]["hops"][0]["index"] == 12
    return "volume 9 first, volume 12 (nearer) from %.0f s on, its global set at 110 s; at most 50 s: from %.0f s" % (
        hops[1]["read at"], over["to"])


@check
def level_after_look():
    """Check that the player faces the point on the "look" line while a script global delays volume 12."""
    turn_complete_by = 70.0
    turned = {}
    for looks in (True, False):
        class RestWorld(LateWorld):
            script_globals = {3: lambda t: 0}
            seen = turned.setdefault(looks, [])

            def read(self):
                if self.t >= turn_complete_by:
                    self.seen.append(abs(geometry.angle_change(self.yaw, geometry.bearing(self.unit(), (-3.0, -4.0)))))
                LateWorld.read(self)
        after_run(130.0, kind=RestWorld, start=(0.0, 0.0, 0.0, 0.0), looks={12: [-3.0, -4.0, 0.0]} if looks else {})
    assert max(turned[True]) <= common.LEVEL_FIGHT_AIM + 2.0 and max(turned[False]) > 60.0, {
        looks: (min(v), max(v)) for looks, v in turned.items()}


@check
def level_after_structure():
    """Check when the player can pursue a structure change while the wait for volume 12 is delayed.
    The structure change ranks after the volume waits. The player postpones the trip to volume 15
    if its route passes the delayed wait. It can go to 15 first if the route to 12 is behind it."""
    to_12, to_15 = [[3.0, 2.0, 0.0], [1.5, 0.0, 0.0], [0.5, -1.5, 0.0]], [[1.5, -1.8, 0.0], [3.0, -2.0, 0.0]]
    with put_back():
        level.LevelAnswer.structure_waits = lambda self, threads, second: [
            (387, 15, {"row": 1, "volume": 15, "from": 2, "to": 0, "priority_penalty": 0, "wanted": 0}, False)]
        by_it = after_run(140.0, ways={12: to_12, 15: to_15})[2]["hops"]
        behind = after_run(140.0, ways={12: to_12[:1] + [[3.1, 2.1, 0.0]], 15: to_12[:1] + to_15})[2]["hops"]
    assert [h["index"] for h in by_it][:2] == [9, 12] and by_it[1]["read at"] >= 109.0, by_it
    assert behind[0]["index"] == 15 and behind[0]["read at"] < 30.0, behind


@check
def level_after_again():
    """Check when an "after" rule applies again to a volume the player has passed.
    Passing the volume clears the delay for other scripts too. Returning to a checkpoint keeps that result
    if the checkpoint comes after the pass. An earlier checkpoint restores the delay.
    When play resumes from a save with no recorded pass, the delay still applies unless the route that leads
    on from the volume is within WAY_JOIN and closer than the route to the volume."""
    lv = still_answer()
    routes = {12: [[1.0, 0.0, 0.0], [3.0, 2.0, 0.0]], 25: [[3.5, 2.5, 0.0], [6.0, 5.0, 0.0]]}
    lv.ways = stand_in_ways(routes, afters={12: {"tests": [(3, "not", 0)], "most": 50.0}})
    lv.watch_value, lv.frame = lambda spec: 0, ((0.0, 0.0, 0.0), 0.0)
    lv.ways_off = "another level"
    assert not lv.too_early(43, 12, 250.0) and not lv.early
    lv.ways_off = None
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
