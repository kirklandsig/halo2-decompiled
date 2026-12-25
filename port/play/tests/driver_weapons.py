"""What the unit carries, and going for another weapon."""
import math
import struct

from driver import watches
from driver.levels import level3
from tests.common import AHEAD, ORIGIN, check, fighter, load_drive


@check
def weapons_are_read():
    """The rounds of the weapon in hand and of the others, and what is left of a charge, in hundredths."""
    drive = load_drive()
    rw = {watches.HELD: 0x0001}
    for i, (handle, both) in enumerate(((0xe1000003, 0x0024006c), (0xe1000004, 0), (0xffffffff, 0x00090009),
                                        (0xe1000005, 7))):
        rw.update(zip(watches.weapon_specs(i), (handle, both)))
    assert watches.rounds(rw) == (0, 0x24 + 0x6c) and watches.rounds({}) == (None, None)
    rw[watches.HELD] = 0x0100
    assert watches.rounds(rw) == (0x24 + 0x6c, 7) and all(w in drive.WATCHES for w in rw)
    # an energy weapon has no rounds: what is left of its charge counts in hundredths once some is spent
    rw[watches.HELD], charge_ = 0x0001, watches.weapon_specs(1)[2]
    for spent_, left_ in ((0.0, 0), (0.25, 75), (0.97, 3), (0.99, 0), (1.0, 0), (None, 0)):
        # (link.py gives its four bytes)
        for as_ in (spent_, spent_ if spent_ is None else struct.pack("<f", spent_)):
            rw[charge_] = as_
            assert watches.rounds(rw) == (left_, 0x24 + 0x6c), (as_, watches.rounds(rw))
    # (a full one too, once its definition is read to have no magazine; a dry weapon with one stays dry)
    # (or a magazine that holds no rounds: the weapon a run took on the fifth level's platform)
    for spent_, (holds_, most_), left_ in ((0.0, (0, None), 100), (0.0, (1, 36), 0), (0.0, (1, 0), 100),
                                           (0.25, (0, None), 75), (1.0, (0, None), 0), (None, (0, None), 0)):
        rw.update(zip(watches.magazine_specs(1)[1:], (holds_, most_)))
        rw[charge_] = spent_ if spent_ is None else struct.pack("<f", spent_)
        assert watches.rounds(rw) == (left_, 0x24 + 0x6c), (spent_, holds_, watches.rounds(rw))
    assert all(w in drive.WATCHES for i in range(4) for w in watches.magazine_specs(i))
    rw.update({watches.HELD: 0x0100, charge_: 0.25})
    assert watches.rounds(rw) == (0x24 + 0x6c, 75) and charge_ in drive.WATCHES
    assert watches.weapon_held(rw) == 0xe1000003 and watches.weapon_held({}) is None


@check
def weapon_of_a_fallen_enemy():
    """Both weapons dry: to where the last enemy fell, and the action button held there; taken when the weapon in hand
    is another, which counts as good for 10 bursts more though it reads no round; else three tries."""
    for takes in (True, False):
        dg_, sentg_, logg_ = fighter([(0, 62, 3, (3.0, 0.0, 0.0), 1)])
        dg_.s.update({"rounds": (0, 0), "weapon": 5})
        assert dg_.fight(1.0, 1000, ORIGIN, AHEAD) and not dg_.s.get("fallen")
        dg_.s["actors"] = []
        dg_.fight(1.0, 1030, ORIGIN, AHEAD)
        assert dg_.s.get("fallen") == [((3.0, 0.0, 0.0), 1030)], (dg_.s.get("fallen"), dg_.s["fight"], logg_)
        assert dg_.take(1032, ORIGIN, AHEAD) and dg_.s["pending"]["target"] == (3.0, 0.0), dg_.s["pending"]
        at_, now_ = (2.9, 0.0, 0.0), 1100
        assert dg_.take(now_, at_, AHEAD) and sentg_[-1] == "+0 press x-button 30t", sentg_[-2:]
        if takes:
            dg_.s["weapon"] = 6
            assert not dg_.take(1141, at_, AHEAD) and "a weapon taken" in logg_[-1] and not dg_.dry(), logg_[-1]
            dg_.s["fresh_bursts"] = 9
            assert not dg_.dry()
            dg_.s["fresh_bursts"] = 10
            assert dg_.dry()
        else:
            while dg_.s.get("take") and now_ < 3000:
                now_ += 50
                dg_.take(now_, at_, AHEAD)
            assert sum("x-button" in l for l in sentg_) == 3 and "no weapon taken" in logg_[-1], (sentg_, logg_[-1])
            assert not dg_.take(now_ + 1, at_, AHEAD), "a second place where none fell"


@check
def weapon_to_take():
    """Which weapon the trip is for, and when none is made."""
    # only the second dry and few rounds in the first: the dry one is taken into the hand before the
    # action button, which changes the weapon in hand; with many rounds left, or a second that has some, nothing
    for have_, takes_ in (((30, 0), True), ((61, 0), False), ((30, 5), False), ((None, None), False)):
        dg_, sentg_, logg_ = fighter([])
        dg_.s.update({"rounds": have_, "weapon": 5, "fallen": [((2.9, 0.1, 0.0), 900)], "actors": []})
        dg_.s.update({"vit_now": (30.0, 70.0, 1.0, 0.4), "hit_at": 700})
        assert not dg_.take(1000, (2.9, 0.0, 0.0), AHEAD), "with the shield down"
        dg_.s.update({"vit_now": (30.0, 70.0, 1.0, 1.0), "hit_at": 900})
        assert not dg_.take(1000, (2.9, 0.0, 0.0), AHEAD), "just hit"
        dg_.s["hit_at"] = 700
        assert dg_.take(1000, (2.9, 0.0, 0.0), AHEAD) == takes_, have_
        if takes_:
            assert sentg_[-1] == "+0 press y-button 4t" and "the second weapon is dry" in logg_[-1], (sentg_, logg_)
            assert dg_.take(1030, (2.9, 0.0, 0.0), AHEAD) and sentg_[-1] == "+0 press y-button 4t", sentg_
            dg_.s.update({"rounds": (0, 30), "weapon": 6})
            assert dg_.take(1041, (2.9, 0.0, 0.0), AHEAD) and sentg_[-1] == "+0 press x-button 30t", sentg_
            dg_.s.update({"rounds": (0, 30), "weapon": 7})
            assert not dg_.take(1082, (2.9, 0.0, 0.0), AHEAD) and "a weapon taken" in logg_[-1], logg_
            assert sum("y-button" in l for l in sentg_) == 1, sentg_
    # on board of the fifth level's platform the second weapon that bursts is changed for a fallen enemy's, whatever the
    # first one has left, once; elsewhere, or with the other one in hand, nothing is
    for more_, takes_ in (({}, True), ({"on_deck": None}, False), ({"weapon": 9}, False), ({"blast": -1}, False)):
        dg_, sentg_, logg_ = fighter([])
        dg_.s.update({"rounds": (96, 8), "weapon": 5, "blast": 9, "on_deck": 500, "fronts": 3, "due": 3, "actors": [],
                      "fallen": [((2.9, 0.1, 0.0), 900)], "vit_now": (30.0, 70.0, 1.0, 1.0), "hit_at": 700}, **more_)
        assert dg_.take(1000, (2.9, 0.0, 0.0), AHEAD) == takes_, more_
        assert dg_.s["due"] == (4 if takes_ else 3), "back to the stand after it"
        if takes_:
            assert sentg_[-1] == "+0 press y-button 4t" and "bursts" in logg_[-1], (sentg_, logg_)
            dg_.s.update({"rounds": (8, 96), "weapon": 9})
            assert dg_.take(1041, (2.9, 0.0, 0.0), AHEAD) and sentg_[-1] == "+0 press x-button 30t", sentg_
            dg_.s.update({"rounds": (100, 96), "weapon": 7, "fallen": [((2.9, 0.1, 0.0), 900)]})
            assert not dg_.take(1082, (2.9, 0.0, 0.0), AHEAD) and dg_.s["blast"] == -1, logg_
            assert not dg_.take(1083, (2.9, 0.0, 0.0), AHEAD), "a second one for nothing"
    # none past an edge of the third level: a run walked off it for one whose owner was read as he fell
    for place_, more_, takes_ in (((50.6, -81.1, -2.2), {}, False), ((50.6, -81.1, -2.2), {"level": 4}, True),
                                  ((47.5, -78.5, -2.0), {}, True)):
        dg_, sentg_, logg_ = fighter([])
        dg_.s.update({"rounds": (0, 0), "weapon": 5, "fallen": [(place_, 900)], "actors": [], "origin": (0.0, 0.0, 0.0),
                      "fa": 0.0, "goal": level3.GOALS.index(35), "vit_now": (30.0, 70.0, 1.0, 1.0)}, **more_)
        assert dg_.take(1000, (48.5, -80.1, -2.0), AHEAD) == takes_, (place_, more_, logg_)
    # and none on the gangway to the seventh level's lift, 1.9 wide over the shaft
    for place_, takes_ in (((0.1, 88.8, 52.0), False), ((-0.4, 90.0, 52.0), False), ((0.4, 91.6, 52.0), True)):
        dg_, sentg_, logg_ = fighter([])
        dg_.s.update({"rounds": (0, 0), "weapon": 5, "fallen": [(place_, 900)], "actors": [],
                      "origin": (0.0, 0.0, 0.0), "level": 7, "fa": 0.0, "goal": 0, "vit_now": (30.0, 70.0, 1.0, 1.0)})
        assert dg_.take(1000, (0.4, 92.6, 52.0), AHEAD) == takes_, (place_, logg_)


@check
def weapons_the_level_keeps():
    """Low on rounds near weapons that the level keeps: by the way's places to them, the dry weapon into the hand, the
    action button; each place once until the level is set back, none with many rounds, far off or under fire."""
    dg_, sentg_, logg_ = fighter([])
    dg_.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5), "goal": level3.GOALS.index(41),
                  "rounds": (30, 0), "weapon": 5, "vit_now": (30.0, 70.0, 1.0, 1.0), "fallen": []})

    def world_(q):
        return dg_.unframe(q) + (q[2] + 7.01,)
    door_, rack_ = world_((19.75, -45.49, -4.0)), world_(level3.RACK_17[-1])
    for more_, at_ in (({"rounds": (170, 40)}, door_), ({"hit_at": 950}, door_),
                       ({"vit_now": (30.0, 70.0, 1.0, 0.5)}, door_),
                       ({}, world_((28.6, -45.49, -4.0))), ({}, world_((19.75, -45.49, -5.4)))):
        kept_ = dict(dg_.s)
        dg_.s.update(more_)
        assert not dg_.take(1000, at_, AHEAD), (more_, at_)
        dg_.s = kept_
    assert dg_.take(1000, door_, AHEAD) and "30 rounds left: to the weapons kept at (+18.58 -42.70" in logg_[-1], logg_
    # (broken off by a fight of 900 ticks before the unit is there: gone to again)
    assert dg_.take(1950, door_, AHEAD) and "30 rounds left: to the weapons kept at (+18.58 -42.70" in logg_[-1], logg_
    assert dg_.s["take"]["t0"] == 1950
    dg_.s.pop("take")
    dg_.s.pop("arms")
    dg_.s.pop("pending", None)
    # (none left at all: with the shield half down too, once nothing has hit it for 60 ticks; from volume 40's side
    # by the way back through the doorway, and each rack of the rows once)
    for hit_, goes_ in ((960, False), (930, True)):
        kept_ = dict(dg_.s, arms={})
        dg_.s.update({"rounds": (0, 0), "vit_now": (30.0, 70.0, 1.0, 0.5), "hit_at": hit_})
        assert dg_.take(1000, door_, AHEAD) == goes_, (hit_, logg_)
        dg_.s = kept_
    ends_ = set()
    for now_ in range(1000, 1008):
        way_ = dg_.arms(now_, world_((28.4, -56.9, -4.0)))
        if way_:
            ends_.add(tuple(way_[-1]))
            assert math.dist(way_[0][:2], world_((27.0, -57.1, -4.0))[:2]) < 0.01, way_
    assert len(ends_) == 7 and way_ is None, ends_
    dg_.s.update({"arms": {}, "rounds": (100, 0)})
    assert dg_.arms(1010, world_((28.4, -56.9, -4.0))) is None and dg_.arms(1010, door_), "a long way with rounds left"
    dg_.s.update({"arms": {}, "rounds": (30, 0)})
    assert dg_.take(1000, door_, AHEAD)
    now_, at_, went_ = 1000, door_, []
    while now_ < 1400 and not any("x-button" in l for l in sentg_):
        if dg_.s.get("pending"):
            at_ = dg_.s["pending"]["target"] + (
                at_[2],) if len(dg_.s["pending"]["target"]) == 2 else dg_.s["pending"]["target"]
            went_.append(tuple(round(x, 2) for x in dg_.frame(at_)[:2]))
        now_ += 45
        dg_.take(now_, at_, AHEAD)
    assert went_ == [q[:2] for q in level3.RACK_17], went_
    assert [l.split()[2] for l in sentg_ if "button" in l] == ["y-button", "x-button"], sentg_
    dg_.s.update({"rounds": (240, 30), "weapon": 8})
    assert not dg_.take(now_ + 41, rack_, AHEAD) and "a weapon taken" in logg_[-1] and not dg_.s.get("take"), logg_
    # (and back by the places it came by)
    assert [q[:2] for q in dg_.s["return"]] == [world_(q)[:2] for q in level3.RACK_17[1::-1]], dg_.s.get("return")
    dg_.s.pop("return")
    dg_.s["rounds"] = (20, 30)
    assert dg_.take(3000, rack_, AHEAD) and "+18.50 -41.50" in logg_[-1], logg_
    dg_.s.pop("take")
    for now_ in range(3100, 3105):
        assert dg_.arms(now_, rack_), dg_.s["arms"]
    assert not dg_.take(3110, rack_, AHEAD) and dg_.take(990, rack_, AHEAD), "again after a set back"
    # (the line back from the row's last rack is the whole of it, wherever the unit came to it from)
    dg_.s["arms"] = {level3.ROWS_17[0][-1]: 1000, level3.ROWS_17[1][-1]: 1000}
    assert len(dg_.arms(1010, world_((18.5, -41.4, -4.0)))) == 2
    assert [q[:2] for q in dg_.s["arms_back"]] == [world_(q)[:2] for q in level3.ROWS_17[2][-2::-1]], dg_.s["arms_back"]
    # (from inside the room by the doorway, and never through the wall to the other row)
    dg_.s.update({"take": None, "arms": {}})
    got_ = dg_.arms(1000, world_((23.0, -45.5, -4.0)))
    assert len(got_) == 6 and math.dist(got_[-1], rack_) < 0.001, got_
    assert math.dist(got_[0], world_(level3.DOOR_17[0])) < 0.001 and \
            math.dist(got_[3], world_(level3.RACK_17[0])) < 0.001
    dg_.s["arms"] = {}
    got_ = dg_.arms(1000, world_((17.2, -49.3, -4.4)))
    assert len(got_) in (6, 7) and math.dist(got_[-1], world_(level3.ROWS_17S[0][-1])) < 0.001 and any(
        math.dist(q, world_((16.7, -46.95, -4.0))) < 0.001 for q in got_), "from the stair's head round the corner"
    dg_.s.update({"arms": {}, "goal": level3.GOALS.index(40)})
    assert len(dg_.arms(1000, world_((24.3, -50.6, -4.0)))) in (9, 10)
