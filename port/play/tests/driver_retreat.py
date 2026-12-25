"""Back to cover on a low shield, forward again, and the runs without either."""
import math
import struct

from driver import levels, watches
from driver.levels import level3, level4
from tests.common import AHEAD, ORIGIN, check, fighter, framed, in_world, load_drive


@check
def retreat_along_the_trail():
    """The way back along the trail to where the shield was full, 4 or more from where it fell, and farther back when
    the body still falls there."""
    drive = load_drive()
    out = []
    dr = drive.Driver(out.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
    for x in range(0, 11):
        dr.s["vit_now"] = (1.0, 1.0, 1.0, 1.0)
        assert not dr.shield(1.0, x * 10, (float(x), 0.0, 0.0), (1.0, 0.0, 0.0))
    dr.s["vit_now"] = (1.0, 1.0, 1.0, 0.3)
    assert dr.shield(2.0, 120, (10.5, 0.0, 0.0), (1.0, 0.0, 0.0))
    trail = dr.s["trail"]
    assert trail[dr.s["retreat_i"]][0] == 6.0 and [p[0] for p in dr.s["retreat_path"]] == [9.0, 8.0, 7.0, 6.0]
    assert out[-2] in ("+0 stick left 0.000 -1.000", "+0 stick left -0.000 -1.000"), out[-3:]
    dr.s.pop("pending")
    assert dr.shield(2.5, 200, (9.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and dr.s["retreat_path"][0][0] == 8.0
    for k, x in enumerate((8.0, 7.0)):
        dr.s.pop("pending")
        assert dr.shield(2.6 + k / 10, 220 + 20 * k, (x, 0.0, 0.0), (1.0, 0.0, 0.0))
    dr.s.pop("pending")
    dr.s["vit_now"] = (1.0, 1.0, 0.7, 0.0)
    assert dr.shield(3.0, 300, (6.0, 0.0, 0.0), (1.0, 0.0, 0.0))
    assert trail[dr.s["retreat_i"]][0] == 5.0 and [p[0] for p in dr.s["retreat_path"]] == [5.0], dr.s["retreat_path"]
    # a shield full again on the way back ends the retreat there, places left or not
    dr.s.pop("pending", None)
    dr.s["vit_now"] = (1.0, 1.0, 1.0, 1.0)
    assert not dr.shield(3.2, 320, (5.6, 0.0, 0.0), (1.0, 0.0, 0.0)) and "retreat" not in dr.s and (
        dr.s["return"][0][0] > 5.6)
    # places more than 1.0 above the unit (it fell off a ledge on the way back) are left out, both ways
    dr.s.update(retreat_path=[(5.0, 0.0, 1.3), (4.0, 0.0, 1.3), (3.0, 0.0, 0.8)], retreat_last=None)
    dr.s.pop("pending", None)
    assert dr.retreat_step(400, (6.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and [p[0] for p in dr.s["retreat_path"]] == [3.0]
    dr.s.update({"return": [(7.0, 0.0, 1.3), (8.0, 0.0, 1.3)], "return_from": 400})
    dr.s.pop("pending", None)
    assert not dr.returning(410, (6.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and "return" not in dr.s


@check
def retreat_and_enemies():
    """A retreat goes to the latest place of the trail that is farther from the enemies, not merely back; none where the
    way back leads to the only enemy near; the fight with one at the unit's side goes on until none is there; and beside
    the goal's box the unit goes on in, whatever its shield, but not from under the box."""
    for foe_, back_to in (((-6.0, 0.0, 0.0), (5.0, 0.0, 0.0)), (None, (-5.0, 0.0, 0.0))):
        de_, sente_, loge_ = fighter([(0, 62, 3, foe_, 1)] if foe_ else [])
        de_.s.update({"vit_now": (1.0, 1.0, 1.0, 0.1), "goal": level3.GOALS.index(16),
                      "trail": [(5.0, 0.0, 0.0), (0.0, 1.0, 0.0), (-5.0, 0.0, 0.0), (-1.0, 0.0, 0.0)],
                      "trail_full": [True] * 4})
        assert de_.shield(1.0, 1000, ORIGIN, AHEAD) and de_.s["retreat_path"][-1] == back_to, \
                (foe_, de_.s["retreat_path"])
    # low on shield with the way back leading to the only enemy near: no way back, the fight goes on
    for foe_, back_ in (((-4.0, 0.0, 0.25), False), ((4.0, 0.0, 0.25), True)):
        db_, sentb_, logb_ = fighter([(0, 60, 3, foe_, 3)])
        db_.s.update({"goal": level3.GOALS.index(40), "vit_now": (30.0, 70.0, 1.0, 0.4), "hit_at": 1000,
                      "trail": [(-5.0, 0.0, 0.0), (-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)],
                      "trail_full": [True] * 3, "dev": {}})
        assert db_.shield(1.0, 1000, ORIGIN, AHEAD) == back_ and ("retreat" in db_.s) == back_, logb_
    # a retreat with an enemy at the unit's side: the fight with it begins within 1.5 and, once on, goes on until
    # none is within step_away, 2.2
    for away, on, fights in ((1.4, False, True), (2.1, False, False), (2.1, True, True), (2.6, True, False)):
        dc_, sentc_, logc_ = fighter([(0, 62, 3, (away, 0.0, 0.25), 1)], hints=0)
        dc_.actors, dc_.shield, calls = (lambda *a: None), (lambda *a: True), []
        dc_.fight = lambda *a, **k: calls.append(a) or True
        dc_.s.update({"goal": level3.GOALS.index(16), "retreat": 900, "hit_at": 990, "play": 1.0, "fa_settled": True,
                      "max_tick": 1000, "fight": {"on": on, "since": 950, "bursts": 0, "pushes": 0, "blows": 0,
                                                  "steps": 0, "dodges": 0, "foes0": 0},
                      "vit_now": (1.0, 1.0, 1.0, 0.1),
                      "passed": [(46, 10)]})
        dc_.play(50.0, 1000, {}, None, ORIGIN, AHEAD)
        assert len(calls) == fights, (away, on, calls, logc_)
    # beside the goal's box the unit goes on in whatever its shield, but not from under the box
    for below, shielded in ((0.0, 0), (-3.0, 1)):
        dc_, sentc_, logc_ = fighter([], hints=0)
        dc_.actors, dc_.fight, calls = (lambda *a: None), (lambda *a, **k: False), []
        dc_.shield = lambda *a: calls.append(a) or True
        dc_.s.update({"goal": level3.GOALS.index(16), "play": 1.0, "fa_settled": True, "max_tick": 1000,
                      "vit_now": (1.0, 1.0, 1.0, 0.1), "passed": [(46, 10)]})
        dc_.play(50.0, 1000, {watches.box_spec(16, o): struct.pack("<3f", *v) for o, v in zip(watches.BOX_FIELDS, (
            (1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (ORIGIN[0] + 1.0, ORIGIN[1] - 1.0, ORIGIN[2] - below), (1.0, 2.0, 2.0)))},
                 None, ORIGIN, AHEAD)
        assert len(calls) == shielded, (below, calls, logc_)


@check
def retreat_to_cover():
    """To the nearest place known to be out of the enemies' sight, whatever the trail, and from there forward again to
    where the shield fell."""
    drive = load_drive()
    for goal_, at_, to_, n_ in ((41, (20.8, -45.2, -4.0), 0, 2), (17, (23.4, -46.7, -4.0), 1, 4),
                                (17, (23.4, -48.0, -4.0), 2, 2), (41, (21.4, -44.5, -4.0), 1, 4),
                                (41, (23.25, -50.0, -4.0), 3, 1), (41, (18.2, -44.5, -4.0), 0, 1),
                                (41, (20.3, -52.5, -4.0), 4, 2),
                                (41, (19.75, -45.49, -5.4), None, 0), (40, (19.75, -45.49, -4.0), None, 0),
                                (41, (26.4, -55.8, -4.0), None, 0)):
        dc_ = framed(fighter([])[0])
        dc_.s["goal"] = level3.GOALS.index(goal_)
        got_ = dc_.cover(in_world(dc_, at_))
        assert (got_ is None) == (to_ is None) and len(got_ or ()) == n_, (goal_, at_, got_)
        assert got_ is None or math.dist(dc_.frame(got_[-1]), level3.COVER_17[to_][0][-1]) < 0.001, (goal_, at_, got_)
    # (volume 39's platform: down its stair; not from under it)
    for goal_, at_, n_ in ((18, (31.1, -63.5, -2.0), 3), (39, (29.0, -63.0, -2.1), 4), (39, (31.0, -63.5, -4.0), 0),
                           (18, (25.0, -62.0, -2.5), 0), (21, (7.5, -76.2, -8.0), 2), (21, (12.0, -81.2, -4.0), 1),
                           ("last", (-38.4, -48.6, -27.0), 3), ("last", (-40.7, -52.7, -27.0), 2),
                           (31, (-7.6, -66.9, -13.0), 2), (31, (-12.4, -65.0, -13.4), 3),
                           (21, (7.5, -76.2, -13.4), 0)):          # (the ramp's own heights; not from under it)
        dc_ = framed(fighter([])[0])
        dc_.s["goal"] = level3.GOALS.index(goal_)
        assert len(dc_.cover(in_world(dc_, at_)) or ()) == n_, (goal_, at_)
    dc_, sentc_, logc_ = fighter([])
    framed(dc_).s["goal"] = level3.GOALS.index(41)
    at_, by_, to_ = (in_world(dc_, q) for q in ((20.8, -45.2, -4.0),) + level3.COVER_17[0][0])
    dc_.s.update({"vit_now": (30.0, 70.0, 1.0, 0.3), "trail": [at_], "trail_full": [True],
                  "actors": [(0, 60, 3, in_world(dc_, (24.7, -43.2, -4.0)), 3)]})
    assert dc_.shield(1.0, 1000, at_, AHEAD) and "out of sight at (+17.75 -43.20 z-4.00)" in " ".join(logc_), logc_
    assert [math.dist(a, b) < 0.001 for a, b in zip(dc_.s["retreat_path"], (by_, to_))] == [True, True], dc_.s
    # (its body falling on the way: still there, not back to an older place of the trail)
    dc_.s.update({"vit_now": (30.0, 70.0, 0.6, 0.0), "pending": None, "trail": [ORIGIN, at_],
                  "trail_full": [True, True], "retreat_i": 1})
    assert dc_.shield(1.5, 1050, at_, AHEAD) and "further back" not in " ".join(logc_), logc_
    assert len(dc_.s["retreat_path"]) == 2, dc_.s["retreat_path"]
    dc_.s.update({"vit_now": (30.0, 70.0, 1.0, 1.0), "pending": None})
    assert not dc_.shield(2.0, 1100, to_, AHEAD) and dc_.s["return"] == [by_, at_], dc_.s
    # (up the ramp before volume 21, its cover 2 over the unit: a place of the trail that high would be dropped)
    dc_, sentc_, logc_ = fighter([])
    framed(dc_).s.update({"goal": level3.GOALS.index(21), "vit_now": (30.0, 70.0, 1.0, 0.3), "trail_full": [True]})
    at_ = in_world(dc_, (8.4, -79.8, -6.2))
    dc_.s["trail"] = [at_]
    assert dc_.shield(1.0, 1000, at_,
                      AHEAD) and len(dc_.s["retreat_path"]) == 2 and dc_.s["pending"]["why"] == "away", (
        dc_.s, logc_)
    dc_.s["retreat_cover"] = False
    assert not dc_.retreat_step(1100, at_, AHEAD) and not dc_.s["retreat_path"], dc_.s
    # a retreat's place not reached is skipped, and with it the others as high where it is up over the unit
    for up_, left_ in ((0.5, [(1.0, 5.0, 0.0)]), (0.1, [(3.0, 0.0, 0.1), (1.0, 5.0, 0.0), (4.0, 0.0, 0.1)])):
        path_ = [(2.0, 0.0, up_), (3.0, 0.0, up_), (1.0, 5.0, 0.0), (4.0, 0.0, up_)]
        drive.Driver.skip_place(path_, ORIGIN)
        assert path_ == left_, (up_, path_)
    dh_ = framed(fighter([])[0])
    dh_.s["goal"] = level3.GOALS.index(17)
    # a cover place an enemy stands at is none
    dh_.s["actors"] = [(0, 62, 3, dh_.unframe((17.0, -43.3)) + (3.01,), 3, 2.0)]
    unit_ = dh_.unframe((18.5, -45.6)) + (3.01,)
    assert dh_.cover(unit_) is None
    dh_.s["actors"] = []
    assert dh_.cover(unit_) is not None


@check
def retreat_that_is_no_use():
    """At a retreat's end still under fire from squads that cannot die: on after 60 ticks, with no retreat for 500. With
    the body falling and the bursts doing no harm: a run along the way."""
    for goal_, hit_, on_ in ((17, 1060, True), (17, 900, False), (40, 1060, False)):
        dr_, sentr_, logr_ = fighter([(0, 60, 3, (4.2, 0.0, 0.0), 3)])
        dr_.s.update({"goal": level3.GOALS.index(goal_), "vit_now": (30.0, 70.0, 0.9, 0.0), "retreat": 950,
                      "hit_at": hit_,
                      "retreat_path": [], "trail": [ORIGIN], "trail_full": [True], "dev": {}})
        assert dr_.shield(1.0, 1000, ORIGIN, AHEAD) and dr_.shield(1.1, 1040, ORIGIN, AHEAD)
        assert dr_.shield(1.2, 1061, ORIGIN, AHEAD) != on_ and (
            "those that cannot die: on" in " ".join(logr_)) == on_, logr_
        if on_:
            assert not dr_.shield(1.3, 1200, ORIGIN, AHEAD) and "retreat" not in dr_.s
            dr_.s["trail"], dr_.s["trail_full"] = [(3.0, 0.0, 0.0)], [True]
            assert dr_.shield(1.4, 1600, ORIGIN, AHEAD) and dr_.s["retreat"] == 1600, "a retreat again later"
    for body_, hit_, harm_, on_ in ((0.7, 1060, 0, True), (0.9, 1060, 0, False), (0.7, 990, 0, False),
                                    (0.7, 1060, 1040, False)):
        dr_, sentr_, logr_ = fighter([(0, 60, 3, (4.2, 0.0, 0.0), 3)])
        dr_.s.update({"goal": level3.GOALS.index(35), "vit_now": (30.0, 70.0, 0.9, 0.0), "retreat": 950, "hit_at": 1000,
                      "retreat_path": [], "trail": [ORIGIN], "trail_full": [True], "dev": {},
                      "fight": {"harm_at": harm_}})
        assert dr_.shield(1.0, 1000, ORIGIN, AHEAD)
        dr_.s.update({"vit_now": (30.0, 70.0, body_, 0.0), "hit_at": hit_})
        assert dr_.shield(1.2, 1061, ORIGIN, AHEAD) != on_ and ("a run for it" in " ".join(logr_)) == on_, \
                (body_, logr_)
        assert dr_.rush(1.3, 1400, ORIGIN, 35, None) == on_ and not dr_.rush(1.4, 1470, ORIGIN, 35, None), dr_.s


@check
def retreat_returns():
    """After a retreat: forward again along the places it went back by, then the way from its nearest place."""
    drive = load_drive()
    outr = []
    db = drive.Driver(outr.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
    db.s["origin"], db.s["fa"] = (0.0, 0.0, 0.0), 0.0
    assert not db.returning(100, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
    db.s["return"], db.s["return_from"], db.s["hint_i"] = [(1.0, 0.0, 0.0), (2.0, 0.0, 0.0)], 100, 7
    assert db.returning(100, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and outr[-2] == "+0 stick left -0.000 1.000", outr
    db.s.pop("pending")
    assert db.returning(130, (1.0, 0.0, 0.0), (1.0, 0.0, 0.0)) and db.s["return"] == [(2.0, 0.0, 0.0)]
    db.s.pop("pending")
    assert not db.returning(160, (2.0, 0.1, 0.0), (1.0, 0.0, 0.0)) and "return" not in db.s and "hint_i" not in db.s


@check
def run_on_the_last_stretch():
    """The last stretch to volume 4 is run: from within 10 of it, no fight and no way back until the unit is there,
    however low the shield gets, for 900 ticks; not from farther off, nor begun with less than 0.6 of the shield, or
    from a retreat with less than all of it."""
    for off_, shield_, later_, ran_ in ((6.0, 0.96, 0, True), (6.0, 0.96, 300, True), (6.0, 0.96, 950, False),
                                        (12.0, 0.96, 0, False), (6.0, 0.9, 0, False)):
        du_, sentu_, logu_ = fighter([(1, 61, 3, (1.5, 0.0, 0.0), 3, 2.0)], hints=0)
        du_.actors, calls = (lambda *a: None), []
        du_.fight = lambda *a, **k: calls.append("fight") or True
        du_.s.update({"goal": level3.GOALS.index(4), "play": 1.0, "fa_settled": True, "max_tick": 1000,
                      "passed": [(35, 10)], "hit_at": 995, "retreat": 990})
        box4 = dict((watches.box_spec(4, o), struct.pack("<3f", *v)) for o, v in zip(watches.BOX_FIELDS, (
            (1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (ORIGIN[0] + off_, ORIGIN[1] - 1.0, ORIGIN[2] - 0.5), (1.0, 2.0, 2.0))))
        box4[watches.VITALITY] = struct.pack("<4f", 30.0, 70.0, 1.0, shield_)
        du_.play(50.0, 1000, box4, None, ORIGIN, AHEAD)
        if later_:
            box4[watches.VITALITY] = struct.pack("<4f", 30.0, 70.0, 0.5, 0.0)
            du_.s["hit_at"] = 995 + later_
            calls.clear()
            du_.play(60.0, 1000 + later_, box4, None, ORIGIN, AHEAD)
        assert (not calls) == ran_ and ("a run for it" in " ".join(logu_)) == (off_ < 10.0 and shield_ > 0.95), (
            off_, shield_, later_, calls, logu_)
        assert not ran_ or "retreat" not in du_.s and any("stick left" in l for l in sentu_[-3:]), (sentu_, logu_)
    far4 = [((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (k_, 0.0, 0.0), (1.0, 1.0, 1.0)) for k_ in (12.0, 14.0)]
    du_.s.update(rush=1000, hint_i=3)
    du_.s.pop("retreat", None)
    assert du_.rush(1.0, 1100, (0.0, 0.0, 0.0), 4, far4[0]) and du_.rush(1.0, 1110, (0.0, 0.0, 0.0), 4, None)
    assert not du_.rush(1.0, 1120, (0.0, 0.0, 0.0), 4, far4[1]) and "the run is over after 120" in logu_[-1], logu_
    du_.run_for(1.0, 1200, (0.0, 0.0, 0.0), "near")
    assert du_.s["hint_i"] == 3
    du_.s["retreat"] = 1190
    du_.run_for(1.0, 1200, (0.0, 0.0, 0.0), "from a retreat")
    assert "hint_i" not in du_.s and "retreat" not in du_.s


@check
def run_off_the_platform():
    """On the platform before volume 21, at its lower end: 150 ticks, then a run off it; none while it is on its way or
    once the unit is off it."""
    dp_, sentp_, logp_ = fighter([])
    framed(dp_).s["goal"] = level3.GOALS.index(21)
    for tick_, at_, runs_ in ((1000, (1.9, -70.8, -13.0), False), (1149, (1.9, -70.8, -13.0), False),
                              (1160, (1.9, -70.8, -12.1), False), (1170, (1.9, -70.8, -13.0), False),
                              (1319, (1.0, -70.8, -13.0), False), (1321, (1.0, -70.8, -13.0), True),
                              (1400, (-3.0, -67.2, -13.0), True), (1530, (-5.6, -67.6, -13.0), False)):
        assert dp_.rush(1.0, tick_, in_world(dp_, at_), 21, None) == runs_, (tick_, logp_)
    assert "150 ticks on the platform at its lower end" in " ".join(logp_), logp_


@check
def run_goes_on():
    """A run that is on goes on over the goal passed, its time begun anew, but not to one that is fought for."""
    for goal_, on_ in ((1031, True), (1037, False)):
        du, sentu, logu = fighter([], face=-1)
        du.s.update({"level": 4, "goal": level4.GOALS.index(goal_), "rush": 400, "rush_for": 500,
                     "passed": []})
        du.passed(10.0, 800, (0.0, 0.0, 0.0), "test")
        assert (du.s.get("rush") == 800) == on_ and ("rush_for" in du.s) == on_, (goal_, du.s)
    assert level4.GOALS[level4.GOALS.index(1037) + 1] in levels.FIGHT_FOR
