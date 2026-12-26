"""port/winplay/tests/test_retreat.py: the way back for the shield: when the unit leaves a fight for
it, by which places it goes, where it rests, and how it gets on to its way again."""

from winplay import player_report
from winplay.player import level, retreat
from winplay.tests.support import change, check, put_back
from winplay.tests.fight_worlds import (
    VIEW, FightWatcher, SquadWorld, at_east, beside_enemy, fire_world_run, quiet_answer, track_east)


@check
def level_retreat():
    """With the retreat, a unit whose shield falls under LEVEL_SHIELD_LOW goes back along its track, stands until its shield is
    full and walks on, and is not killed where a unit without it is. From a stand for a squad's end within an enemy's reach it
    steps back too."""
    w, lv = fire_world_run(retreat=True)
    s = lv.summary()
    went = s["vitality"]["retreats"]
    assert w.deaths == 0 and went and went[0]["back"] >= retreat.LEVEL_RETREAT_MIN and \
        went[0]["ended"] and went[0]["ended"].startswith("the shield is full"), (w.deaths, went)
    assert [p[0] for p in w.passed] == [9, 12], w.passed
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "retreat at" in text and "0 deaths" in text, text

    class StoodWorld(SquadWorld):
        def read(self):
            self.reach = 3.6 if self.living_wait() else 0.0
            SquadWorld.read(self)

    def stood(**kw):
        return fire_world_run(watcher=FightWatcher, kind=StoodWorld, foe_until=1e9, foe=(3.0, 4.95, 1.0), limit=150.0,
                              shield=0.1, body=0.05, **kw)
    with put_back():
        change(LEVEL_RETREAT_MIN=2.5)     # (its track is 3.4 long in all)
        (stays, _), (back, lv) = stood(retreat=False), stood()
    steps = lv.summary()["vitality"]["retreats"]
    assert stays.deaths >= 1 and back.deaths == 0 and steps and steps[0]["answering"] is None and \
        steps[0]["ended"].startswith("the shield is full"), (stays.deaths, back.deaths, steps, [r["what"] for r in lv.rows][-10:])
    return "%d retreat(s), 0 deaths, volume 12 at %.0f s (the lowest body %.2f)" % (len(went), w.passed[-1][1], w.lowest)


@check
def level_retreat_way():
    """On a kept way that the retreat goes back along, the walk then goes forward again by the places it went back by: into
    the list that says how each leg is made too, where the way has one."""
    places = [[3.0, 2.0, 0.0], [2.0, 3.0, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
              [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {12: places}}
    for ways in (way, dict(way, jumps={12: places[-1:]})):
        w, lv = fire_world_run(retreat=True, ways=ways, body=0.1)
        s = lv.summary()
        walked = s["way file"]["walked"]
        assert lv.problem is None and w.deaths == 0 and [p[0] for p in w.passed] == [9, 12] and s["vitality"]["retreats"] and \
            any(n.get("again after a retreat") for n in walked), (lv.problem, w.deaths, w.passed, s["vitality"]["retreats"], walked)
    return "forward again on a plain way and on one with a jump"


@check
def level_rest_in_fire():
    """A place to rest that is in an enemy's fire. After a set back to one the unit walks on with the first hit: without the
    rule it stands there for its shield and is lost, again and again. And a retreat whose shield has not risen for
    LEVEL_RETREAT_FILL seconds goes further back or on, not after LEVEL_RETREAT_MOST."""
    go = lambda **kw: fire_world_run(foe_until=1e9, **kw)
    here = dict(foe=(-1.2, -1.0, 1.0), reach=2.6, shield=0.15, body=0.2, back_at=45.0, limit=200.0)
    w, lv = go(**here)
    quiet = level.LevelAnswer.read_vitals

    def unhit(self, second):
        got = quiet(self, second)
        if self.back_rest is not None:
            self.hit_at = None              # (as if a hit did not end the rest)
        return got
    with put_back():
        level.LevelAnswer.read_vitals = unhit
        w2, lv2 = go(**here)
    assert w.deaths == 0 and [p[0] for p in w.passed] == [9, 9, 12] and w2.deaths >= 2, (w.deaths, w.passed, w2.deaths,
                                                                                        w2.passed)
    rest = lv.summary()["vitality"]["stands after a set back"]
    assert rest and rest[0][1] - rest[0][0] <= 5.0, rest
    # a retreat everywhere in reach: the shield low, the body whole
    there = dict(foe=(1.0, 3.0, 1.0), reach=60.0, shield=0.05, body=0.0, limit=200.0)
    w3, lv3 = go(**there)
    with put_back():
        change(LEVEL_RETREAT_FILL=1e9)
        w4, lv4 = go(**there)
    told = [r["what"] for r in lv3.rows if "has not risen" in r["what"]]
    assert told and not [r for r in lv4.rows if "has not risen" in r["what"]], told
    assert [p[0] for p in w3.passed] == [p[0] for p in w4.passed] == [9, 12] and w3.passed[-1][1] < w4.passed[-1][1] - 15.0, (
        w3.passed, w4.passed)
    return "rested %.0f s after the set back, 0 lives lost (%d without the rule); a shield that did not rise: there at %.0f s, " \
        "not %.0f" % (rest[0][1] - rest[0][0], w2.deaths, w3.passed[-1][1], w4.passed[-1][1])


@check
def level_fight_or_back():
    """With its shield low the unit leaves the fight for a retreat only where there is somewhere to go back to: by the track,
    or, with the track begun anew at a jump, by the way it came."""
    way = {"places": [[x, 0.0, 1.0] for x in (-9.0, -6.0, -3.0, -1.0, 2.0)], "at": 4, "runs": [False] * 5, "volume": 27}
    for kept in (None, way):
        lv = beside_enemy(3.5, shield=1.0)
        lv.state, lv.target, lv.kept, lv.vital["shield"] = "walk", (40, 27), kept, 0.2
        lv.track = [{"at": [0.0, 0.0, 1.0], "full": False, "second": 9.0}]
        fought = [lv.fight_step(VIEW, None, 10.0, 10.0, at_east(0.0)) for _ in (1, 2)]
        assert (lv.fight is not None and all(fought)) == (kept is None), (kept, fought, lv.fights[-1])
        assert (lv.back_path([0.0, 0.0, 1.0], 0, None) is None) == (kept is None), kept
    assert lv.way_back([0.0, 0.0, 1.0]) == ([[-1.0, 0.0, 1.0], [-3.0, 0.0, 1.0], [-6.0, 0.0, 1.0], [-9.0, 0.0, 1.0]], 9.0)
    assert lv.way_back([-5.5, 0.0, 1.0])[0] == [[-6.0, 0.0, 1.0], [-9.0, 0.0, 1.0]]     # (not forward again from further back)


@check
def level_cover():
    """A retreat from inside a way file's cover box goes by its places to the last, out of the enemy's reach, and in a stand
    the unit comes out again by them."""
    class CoverWorld(SquadWorld):
        """The unit is in the enemy's reach where its stand begins."""

        def read(self):
            self.reach = 3.6 if self.living_wait() else 0.0
            SquadWorld.read(self)

    def go(covers):
        way = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "ways": {},
               "covers": covers}
        w, lv = fire_world_run(watcher=FightWatcher, kind=CoverWorld, foe_until=1e9, foe=(3.0, 4.95, 1.0), limit=150.0,
                               shield=0.1, body=0.05, ways=way)
        return w, lv, lv.summary()["vitality"]["retreats"]
    w, lv, retreats = go([{"volume": 9, "box": [1.0, 5.0, 0.5, 4.0], "places": [[3.0, 1.0, 0.0], [3.0, -1.5, 0.0]]}])
    assert w.deaths == 0 and retreats and retreats[0]["cover"] == 9 and \
        retreats[0]["ended"].startswith("the shield is full") and abs(retreats[0]["stood at"][1] + 1.5) <= 0.6, (
            w.deaths, retreats)
    said = [r["what"] for r in lv.rows]
    assert any("out from the place out of sight, place 1 of 1" in line for line in said), said[-8:]
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "to a place out of sight" in text, text
    w2, _, retreats2 = go([])
    assert not any(r.get("cover") for r in retreats2), retreats2
    return "%d deaths, back along the track %d" % (w.deaths, w2.deaths)


@check
def level_retreat_track():
    """A retreat leaves out the loops that the retreats before it made. With rounds left it goes before a weapon on the floor,
    and none begins while one has just failed."""
    lv = quiet_answer()
    xs = [0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 5.1, 4.1, 3.1, 4.0, 5.0, 6.1, 7.0, 8.0]
    lv.track = [{"at": [x, 0.0, 1.0], "full": x == 0.0, "second": 1.0} for x in xs]
    lv.vital = {"body": 1.0, "shield": 0.2}
    assert lv.begin_retreat(2.0, at_east(8.0), len(xs) - 1) and \
        [q[0] for q in lv.retreat["places"]] == [8.0, 7.0, 6.0, 5.0, 4.0, 3.0, 2.0, 1.0, 0.0], lv.retreat["places"]
    lv.track[3]["at"][2] = 4.0  # (one under the other are two)
    assert [lv.track[k]["at"][0] for k in lv.track_back(9)] == [3.1, 4.0, 3.0, 2.0, 1.0, 0.0]

    weapon = {"index": 9, "slot": 0, "loaded": 0, "spare": 40}
    lv.arms, lv.retreat_on = {"slot": 0, "held": [weapon]}, True
    lv.vital["max shield"] = 1.0
    turns = [lv.going_back(2.0)]
    lv.retreat_quiet = 5.0
    turns.append(lv.going_back(2.0))
    lv.retreat_quiet, weapon["spare"] = None, 0
    turns.append(lv.going_back(2.0))
    assert turns == [True, False, False], turns


def way_east(first, last, **more):
    """A way to volume 12 that is on its way from FIRST to LAST along y = 0."""
    count = last - first + 1
    return dict({"places": [[float(x), 0.0, 1.0] for x in range(first, last + 1)], "runs": [False] * count, "volume": 12,
                 "fails": 0, "backs": 0, "note": {"reached": 0}}, **more)


@check
def level_way_after_retreat():
    """A unit pushed off its way joins it again where it is nearest, and does not walk back to where it was left; one pushed
    further off than that has its way ended, when there is a planner to plan one from there."""
    lv = quiet_answer()
    lv.track, lv.vital = track_east(9), {"body": 1.0, "shield": 0.2}
    for flung, joined in ((0.0, (11, 5)), (20.0, (9, 2))):
        assert lv.begin_retreat(2.0, at_east(8.0), 8), flung
        lv.retreat["walked"] = [[8.0, flung, 1.0], [7.0, flung, 1.0], [6.0, flung, 1.0]]
        kept = lv.kept = way_east(4, 12, at=5)
        lv.end_retreat("the shield is full again (1.00)", 3.0, at_east(6.2, 1.0))
        assert (len(kept["places"]), kept["at"]) == joined, (flung, kept)
    lv.kept, lv.planner, lv.retreat = way_east(4, 12, at=5), object(), None
    assert lv.follow_way(VIEW, None, 4.0, 4.0, at_east(6.2, 14.0)) is False and lv.kept is None


@check
def level_run_gives_way():
    """A run that has not begun gives way to the retreat once, with the shield low; one that has begun does not."""
    for shield, may, begun, gave in ((0.2, True, False, True), (0.8, True, False, False), (0.2, False, False, False),
                                     (0.2, True, True, False)):
        lv = quiet_answer()
        lv.ways, lv.track = None, track_east(9)
        lv.vital = {"body": 1.0, "shield": shield, "max shield": 1.0, "second": 10.0, "place": None}
        lv.others = [{"distance": 5.0, "kind": 0, "same team": False, "index": 4, "team": 0, "peace": False, "height": 0.0,
                      "at": [13.0, 0.0, 1.0], "body": 1.0, "shield": 1.0}]
        lv.kept = way_east(8, 12, at=1, runs=[True] * 5, note={"reached": 0, "places": 5, "pushes": 0})
        if not may:
            lv.kept["gives way"] = False
        if begun:
            lv.kept["run begun"] = True
        assert lv.follow_way(VIEW, None, 10.0, 10.0, at_east(8.0))
        got = (lv.retreat is not None, bool(lv.kept.get("run begun")), "gave way" in lv.kept["note"])
        assert got == (gave, not gave, gave), (shield, may, begun, got)
