"""The driver's fights: from when to when, with whom, and what the hands and feet do in them."""
import math
import struct

from driver import aim, fight, geometry, levels, look, shooting, watches
from driver.levels import level3, level7
from tests.common import AHEAD, ORIGIN, check, facing, fighter, load_drive
from tests.worlds import ToyAim


def fires(sent):
    """Whether the lines hold the trigger down from now on."""
    return "+0 down right-trigger" in sent


def turns(sent):
    """The pushes of the look stick among the lines, as (side, up)."""
    return [tuple(map(float, l.split()[3:5])) for l in sent if " stick right " in l and not l.endswith(" 0 0")]


def feet(sent):
    """The pushes of the move stick."""
    return [tuple(map(float, l.split()[3:5])) for l in sent if " stick left " in l and not l.endswith(" 0 0")]


@check
def fight_begins_and_ends():
    """No fight without a hit or an enemy very near; then the walk's steps are dropped, the view goes to the enemy, and
    the trigger is held once it is on it and no friend stands in the line; and the fight ends when no enemy is near."""
    d, sent, log = fighter([(0, 60, 3, (0.0, 6.0, 0.25)), (1, 61, 2, (3.0, 0.0, 0.0))])
    assert not d.fight(1.0, 100, ORIGIN, AHEAD) and not sent
    assert d.enemy(3) and not d.enemy(2) and not d.enemy(1)
    d.s.update(hit_at=5, pending={"t0": 90, "n": 60})
    assert d.fight(2.0, 110, ORIGIN, AHEAD) and "pending" not in d.s
    assert sent[:3] == ["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"], sent
    assert turns(sent)[-1][0] < -0.9 and not fires(sent), sent          # (it stands on the left)
    del sent[:]
    assert d.fight(4.0, 140, ORIGIN, facing(90)) and fires(sent), sent
    del sent[:]
    d.s["actors"].append((2, 61, 2, (0.0, 3.0, 0.0)))
    assert d.fight(5.0, 150, ORIGIN, facing(90)) and not fires(sent) and "+0 up right-trigger" in sent, sent
    d.s["actors"] = [(1, 61, 2, (3.0, 0.0, 0.0))]
    on = [d.fight(6.0 + k, 160 + 10 * k, ORIGIN, facing(90)) for k in range(3)]
    assert on == [True, True, False] and sent[-1] == "+0 stick right 0 0" and \
            "the fight ends (no enemy near)" in log[-1], (on, sent, log[-1])
    assert not d.fight(9.0, 200, ORIGIN, AHEAD)
    # the rest after it is cut short by a hit since its end, not by an enemy 3.5 away alone
    d.s["actors"] = [(0, 60, 3, (0.0, 3.5, 0.25))]
    assert d.s["fight"]["rest_until"] == 180 + fight.REST and not d.fight(9.5, 210, ORIGIN, AHEAD)
    d.s["hit_at"] = 215
    assert d.fight(9.6, 220, ORIGIN, AHEAD) and "a fight begins" in " ".join(log[-2:]), log[-2:]
    d.fight_end(230, "the test")
    # one of a later game time, the level set back since, is forgotten
    d.s["fight"].update({"on": True, "since": 5000, "said": 5040})
    d.s["hit_at"] = 5050
    d.s["actors"] = [(0, 60, 3, (0.0, 6.0, 0.25))]
    assert not d.fight(9.65, 240, ORIGIN, AHEAD) and "hit_at" not in d.s and "on" not in d.s["fight"] and \
            sent[-1] == "+0 stick right 0 0"
    # at a retreat's end, still hit: shield() says that the unit stands there, and a fight with stand set needs no rest
    d.s.update(vit_now=(1.0, 1.0, 1.0, 0.3), retreat=250, retreat_path=[])
    assert d.shield(9.66, 260, ORIGIN, AHEAD) and d.s["retreat_stood"] == 260
    d.s["hit_at"], d.s["fight"]["rest_until"] = 255, 900
    assert not d.fight(9.67, 260, ORIGIN, AHEAD) and d.fight(9.67, 260, ORIGIN, AHEAD, True)


@check
def fight_turns_both_ways_at_once():
    """An enemy above, or a view left far up or down by the walk: one push for both axes, and no
    shot before it is over."""
    for place, looks, up in (((2.4, 0.0, 2.55), 0.0, 1), ((3.0, 0.0, 0.25), 50.0, -1), ((3.0, 0.0, 0.25), -70.0, 1)):
        d, sent, _ = fighter([(0, 62, 3, place)])
        assert d.fight(1.0, 1000, ORIGIN, facing(0, looks)) and turns(sent)[-1][1] * up > 0.3 and not fires(sent), \
                (place, looks, sent)
    assert d.fight(1.1, 1004, ORIGIN, AHEAD) and fires(sent), sent


@check
def fight_steps():
    """A step back from an enemy at arm's length, to the side after one that moved nothing; under fire from side to
    side; and past a friend that stood in the line for 30 ticks, to the other side when the first step moved nothing."""
    d, sent, _ = fighter([(0, 60, 3, (-1.5, 0.0, 0.25))])
    assert d.fight(1.0, 1000, ORIGIN, AHEAD) and feet(sent)[-1] == (0.0, 1.0) and \
            d.s["fight"]["step"]["t0"] == 1000, sent
    assert d.fight(1.1, 1032, ORIGIN, facing(150)) and d.s["fight"]["blocked"] == 1 and len(feet(sent)) == 2, sent
    d.fight_end(1040, "the test")
    assert sent[-2:] == ["+0 stick right 0 0", "+0 stick left 0 0"], sent
    assert d.fight(1.2, 1300, ORIGIN, facing(150)) and "step" in d.s["fight"]
    d.fight_end(1301, "the shield is low")
    assert sent[-1] == "+0 stick right 0 0", "a retreat's first push is taken back"
    d, sent, _ = fighter([(0, 60, 3, (6.0, 0.0, 0.25))])
    d.s["hit_at"] = 1000
    for tick, y in ((1000, 0.0), (1016, -1.0), (1032, 0.0)):
        assert d.fight(tick / 30.0, tick, (0.0, y, 0.0), AHEAD)
    sides = [x for x, _ in feet(sent)]
    assert len(sides) == 3 and all(abs(x) > 0.9 for x in sides) and sides[0] * sides[1] < 0.0, sides
    d, sent, _ = fighter([(0, 60, 3, (6.0, 0.0, 0.25)), (1, 20, 2, (2.5, 0.0, 0.25))])
    d.s["hit_at"] = 880
    for tick, step in ((1000, None), (1016, None), (1031, (1.0, 0.0)), (1042, None), (1048, (-1.0, 0.0))):
        del sent[:]
        assert d.fight(1.0, tick, ORIGIN, AHEAD) and feet(sent) == ([step] if step else []), (tick, sent)


@check
def fight_steps_on_known_floor():
    """Before a goal with an edge near a step back goes only where the unit has walked: straight back, else to a side of
    it, else none. Before any other goal straight back, whatever the trail."""
    for goal, trail, way in ((35, (-0.6, 0.0), 180.0), (35, (0.0, 0.6), 90.0), (35, (3.0, 0.0), None),
                             (40, (3.0, 0.0), 180.0)):
        d, _, _ = fighter([])
        d.s.update({"goal": level3.GOALS.index(goal), "trail": [trail + (0.0,)]})
        f = {"steps": 0}
        d.step_back(f, (1.0, 0.0, 0.0), ORIGIN, 1000)
        assert (way is None) == ("step" not in f) and (way is None or
                                                       abs(geometry.half_turn(math.degrees(
                                                               f["step"]["way"]) - way)) < 0.01), (goal, trail, f)
        assert d.footing(ORIGIN, 0.0) == (goal == 40)


@check
def fight_blows():
    """A blow at one in reach and in front, once in 25 ticks, with bursts between. Up to one that stands after its full
    bursts, for a blow; at once with both weapons dry, but not with a weapon just taken, that may still fire; and not
    into three that see the unit with rounds left."""
    d, sent, _ = fighter([(0, 60, 3, (1.0, 0.0, 0.25))], step_away=0)
    for tick, blow in ((1000, True), (1010, False), (1026, True)):
        del sent[:]
        assert d.fight(1.0, tick, ORIGIN, AHEAD) and \
                ("+0 press b-button 4t" in sent) == blow != fires(sent), (tick, sent)
    d, sent, log = fighter([(0, 60, 3, (3.0, 0.0, 0.25))])
    d.s.update(vit_now=(30.0, 70.0, 1.0, 1.0), hit_at=880)
    for k in range(5):
        assert d.fight(1.0, 1000 + 16 * k, ORIGIN, AHEAD)
    assert (0.0, 1.0) in feet(sent) and "up to it" in " ".join(log), sent
    d.s["actors"] = [(0, 60, 3, (1.2, 0.0, 0.25))]
    assert d.fight(1.0, 1080, ORIGIN, AHEAD) and "+0 press b-button 4t" in sent, sent[-6:]
    for rounds, fresh, goes in (((0, 0), None, True), ((0, 12), None, False), ((9, 0), None, False),
                                ((0, 0), 5, False)):
        d, sent, log = fighter([(0, 60, 3, (3.0, 0.0, 0.25))])
        d.s.update({"vit_now": (30.0, 70.0, 1.0, 1.0), "hit_at": 880, "rounds": rounds, "weapon": 5, "fresh": fresh})
        assert d.fight(1.0, 1000, ORIGIN, AHEAD) and ("both weapons dry" in " ".join(log)) == goes == (
                (0.0, 1.0) in feet(sent)), (rounds, sent)
    for others, rounds, goes in ((0, (90, 30), True), (1, (90, 30), True), (2, (90, 30), False), (2, (0, 0), True)):
        d, sent, log = fighter([(0, 60, 3, (4.0, 0.0, 0.25), 3, 0.7)] + [(1 + k, 61, 3, (6.0, 2.0 + k, 0.25), 3, 2.0)
                                                                         for k in range(others)])
        d.s.update({"vit_now": (30.0, 70.0, 1.0, 0.9), "hit_at": 880, "rounds": rounds})
        assert d.fight(1.0, 1000, ORIGIN, AHEAD)
        d.s["fight"]["worked"] = 50
        d.fight(1.1, 1016, ORIGIN, AHEAD)
        assert ("up to it for a blow" in " ".join(log)) == goes, (others, rounds, log)
    # with both dry after two bursts without harm, a grenade's harm or not; and it is not left alone then
    d, sent, log = fighter([(0, 60, 3, (4.0, 0.0, 0.25), 3, 2.0)])
    d.s.update({"vit_now": (30.0, 70.0, 1.0, 0.9), "hit_at": 880, "rounds": (0, 0)})
    assert d.fight(1.0, 1000, ORIGIN, AHEAD)
    for tick, dry, charges in ((1012, 1, 0), (1024, 5, 1)):
        d.s["fight"].update(harm=0.8, dry=dry, charges=0, step=None, worked=0)
        d.fight(1.1, tick, ORIGIN, AHEAD)
        assert d.s["fight"]["charges"] == charges and "left alone" not in " ".join(log), (tick, log, d.s["fight"])


@check
def fight_throws():
    """A grenade at two enemies together, once in 90 ticks; none with a friend beside them."""
    two = [(0, 60, 3, (4.0, 0.0, 0.25)), (3, 60, 3, (5.0, 0.5, 0.25))]
    for friend, throws in (([], 1), ([(1, 20, 2, (4.5, 1.5, 0.25))], 0)):
        d, sent, _ = fighter(two + friend)
        d.s["hit_at"] = 880
        for k in range(4):
            assert d.fight(1.0, 1000 + 16 * k, ORIGIN, AHEAD)
        assert sum("press left-trigger 4t" in l for l in sent) == throws, (friend, sent)


@check
def fight_that_does_no_harm_ends():
    """After 150 ticks: not with an enemy close, nor with the shield under 0.8, nor while the bursts take from the
    enemy, nor on the way to volumes 45 and 46, whose waits end with the enemies beaten. And no fight is broken off by
    time while it takes of its target."""
    for away, shield, ends in ((3.0, 1.0, True), (3.0, 0.7, False), (2.0, 1.0, False)):
        d, _, log = fighter([(0, 60, 3, (away, 0.0, 0.25))])
        d.s["vit_now"], d.s["hit_at"] = (30.0, 70.0, 1.0, shield), 1000
        assert d.fight(1.0, 1000, ORIGIN, AHEAD) and d.fight(1.0, 1149, ORIGIN, AHEAD)
        assert d.fight(1.0, 1150, ORIGIN, AHEAD) != ends and ("the shield holds" in log[-1]) == ends, log[-2:]
    d, _, log = fighter([])
    d.s["vit_now"], d.s["hit_at"] = (30.0, 70.0, 1.0, 1.0), 1000
    for tick, left in ((1000, 2.0), (1100, 1.8), (1200, 1.8), (1249, 1.8)):
        d.s["actors"] = [(0, 60, 3, (3.0, 0.0, 0.25), 3, left)]
        assert d.fight(1.0, tick, ORIGIN, AHEAD), (tick, log[-1])
    assert not d.fight(1.0, 1250, ORIGIN, AHEAD) and "the shield holds" in log[-1], log[-1]
    d, _, _ = fighter([(0, 60, 3, (5.5, 0.0, 0.25))])
    d.s["vit_now"], d.s["goal"] = (30.0, 70.0, 1.0, 1.0), level3.GOALS.index(45)
    assert all(d.fight(1.0, tick, ORIGIN, AHEAD) for tick in (1000, 1149, 1300))
    for harms in (False, True):
        d, _, log = fighter([(1, 60, 3, (4.0, 0.0, 0.25), 3, 1.0)])
        d.s["hit_at"] = 990
        assert d.fight(1.0, 1000, ORIGIN, AHEAD)
        d.s["hit_at"] = 1000 + fight.MOST
        d.s["fight"]["harm_at"] = 980 + fight.MOST if harms else -10000
        d.fight(2.0, 1010 + fight.MOST, ORIGIN, AHEAD)
        assert d.s["fight"]["on"] == harms, (harms, log)


@check
def fight_begins_by_what_is_there():
    """The rest after a fight is over at once with an enemy within 3, hit or not. Three enemies in range that see the
    unit begin a fight before the first hit, two or three that do not see it do not; and one within 12 that sees it
    brings the quick samples."""
    for away, on in ((2.8, True), (3.8, False)):
        d, _, log = fighter([(0, 60, 3, (away, 0.0, 0.25))])
        d.s["fight"] = {"on": True, "since": 900, "bursts": 0, "pushes": 0, "blows": 0, "steps": 0,
                        "dodges": 0, "foes0": 0}
        d.fight_end(1000, "the test")
        assert d.fight(1.0, 1050, ORIGIN, AHEAD) == on, log[-2:]
    for sights_, begun_ in (((3, 2, 1), True), ((3, 2), False), ((3, 2, 0), False), ((3, 2, -1), False),
                            ((3, 2, None), False)):
        df_, sentf_, logf_ = fighter([(k, 13, 3, (5.8 + k, 0.5 * k, 0.0), v) for k, v in enumerate(sights_)])
        assert bool(df_.fight(1.0, 1000, ORIGIN, AHEAD)) == begun_, (sights_, logf_)
        df_.sampler = type("Every", (), {"every": 0.12})()
        df_.sample_rate(1000)
        assert df_.sampler.every == (0.12 if begun_ else 1.0)
        row = watches.actor_specs(0)
        df_.s["fight"] = {}
        df_.actors(2.0, 1100, {watches.TEAM: 1, row[0]: 1, row[2]: 13, row[3]: struct.pack("<3f", 11.0, 0.0, 0.0),
                               row[4]: 3}, ORIGIN, AHEAD)
        assert "seen_at" not in df_.s, df_.s      # (its sight of the unit unread)
        df_.s["seen_at"] = 1090
        df_.sample_rate(1100)
        assert df_.sampler.every == 0.12
        df_.sample_rate(1300)
        assert df_.sampler.every == 1.0


@check
def fight_leaves_alone():
    """An enemy that stands still under eight full bursts and hits nothing is left alone while it stays there."""
    d, sent, log = fighter([(0, 60, 3, (3.0, 0.0, 0.25))])
    d.s["goal"] = level3.GOALS.index(45)
    for k in range(8):
        assert d.fight(1.0, 1000 + 16 * k, ORIGIN, AHEAD)
    assert d.fight(1.0, 1128, ORIGIN, AHEAD) and "left alone" in log[-1], log[-2:]
    del sent[:]
    for k in range(3):
        d.fight(1.0, 1140 + 10 * k, ORIGIN, AHEAD)
    assert not d.s["fight"]["on"] and not fires(sent) and not d.fight(1.0, 1500, ORIGIN, AHEAD), sent
    d.s["actors"] = [(0, 60, 3, (3.0, 1.0, 0.25))]
    assert d.fight(1.0, 1510, ORIGIN, AHEAD)
    # one whose body and shield four full bursts do not lower is left alone while it stays there; one they lower
    # is fought on; one within step_away is never left, nor one within 5.0 that hits the unit
    for away, falls, stays, hit_ in ((3.5, 0.0, False, False), (5.5, 0.0, False, True), (3.5, 0.0, True, True),
                                     (3.5, 0.05, True, True), (2.0, 0.0, True, True)):
        dz_, sentz, logz = fighter([(0, 60, 3, (away, 0.0, 0.25), 1, 2.0)], charge=0, step_away=2.2)
        dz_.s["goal"] = level3.GOALS.index(45)
        for k in range(7):
            dz_.s["hit_at"] = 1000 + 16 * k if hit_ else 930
            dz_.s["actors"] = [(0, 60, 3, (away, 0.0, 0.25), 1, 2.0 - falls * k)]
            dz_.fight(1.0, 1000 + 16 * k, ORIGIN, AHEAD)
        assert ("lost nothing to 4 full bursts" in " ".join(logz)) != stays, (away, falls, hit_, logz)
        assert (0 in dz_.s.get("spent", {})) != stays
        if falls:
            assert abs(dz_.s["fight"]["harm"] - 0.3) < 1e-6, dz_.s["fight"]


@check
def fight_by_the_goal():
    """On the way to volume 42 an enemy 2.4 above is walked past, one on the same floor fought; a blow is not gone up
    to one out of reach above. An enemy 5 away begins a fight on the way to volume 43 only, and not one of script
    346's squads, which cannot die before a door past volume 42 opens. One 5.0 over the unit begins one before volume
    21, whose group flies."""
    for goal, height, fights in ((42, 2.4, False), (42, 0.25, True), (43, 2.4, True)):
        d, _, log = fighter([(0, 62, 3, (2.4, 0.0, height))])
        d.s.update(goal=level3.GOALS.index(goal), hit_at=1000, vit_now=(30.0, 70.0, 1.0, 1.0), dev={445: 1.0})
        assert bool(d.fight(1.0, 1000, ORIGIN, AHEAD)) == fights, (goal, height)
        for k in range(1, 7):
            d.fight(1.0, 1000 + 16 * k, ORIGIN, facing(0, 42) if height > 1.0 else AHEAD)
        assert ("up to it" in " ".join(log)) == (height < 1.0), (goal, height, log)
    # nearer or farther by the goal: an enemy 5 away begins a fight on the way to volume 43 only
    dg, sentg, logg = fighter([(0, 60, 3, (5.0, 0.0, 0.25))])
    assert not dg.fight(1.0, 1000, ORIGIN, AHEAD)
    dg.s["goal"] = level3.GOALS.index(43)
    # (not while script 346's squads cannot die, before the doors past volume 42 open: only one at its side;
    # another squad's is fought there)
    dg.s["actors"] = [(0, 62, 3, (5.0, 0.0, 0.25))]
    assert not dg.fight(1.1, 1010, ORIGIN, AHEAD)
    dg.s["dev"] = {445: 0.1, 446: 0.3}
    assert dg.fight(1.1, 1010, ORIGIN, AHEAD)
    dg, sentg, logg = fighter([(0, 60, 3, (5.0, 0.0, 0.25))])
    dg.s["goal"] = level3.GOALS.index(43)
    assert dg.fight(1.1, 1010, ORIGIN, AHEAD)
    # one 5.0 over the unit begins a fight before volume 21, whose group flies, and before no other
    for goal_, begun_ in ((21, True), (35, False)):
        df_, sentf_, logf_ = fighter([(1, 89, 3, (3.0, 0.0, 5.0), 3, 1.0)])
        df_.s.update({"goal": level3.GOALS.index(goal_), "hit_at": 990})
        assert df_.fight(1.0, 1000, ORIGIN, AHEAD) == begun_, (goal_, logf_)


@check
def fight_target():
    """The target is the nearest enemy that sees the unit, whatever stands nearer and does not; one within step_away
    comes first all the same. The last one is kept while no other is much nearer, for one sample in which it does not
    see the unit, and a new one for 60 ticks."""
    d, _, _ = fighter([(0, 60, 3, (7.0, 0.0, 0.25)), (5, 62, 3, (6.0, 1.0, 0.25))])
    d.s.update(hit_at=295, fight={"target": 0})
    assert d.fight(9.7, 300, ORIGIN, AHEAD) and d.s["fight"]["target"] == 0
    d.s["actors"].append((6, 62, 3, (-2.5, 0.0, 0.25)))
    assert d.fight(9.8, 310, ORIGIN, AHEAD) and d.s["fight"]["target"] == 6
    for foes_, aim_ in (([(0, 60, 3, (0.0, 3.0, 0.0), 0, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)], 1),
                         ([(0, 60, 3, (0.0, 3.0, 0.0), 2, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)], 0),
                         ([(0, 60, 3, (0.0, 1.5, 0.0), 0, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)], 0),
                         ([(0, 60, 3, (0.0, 3.0, 0.0), 0, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 0, 2.0)], 0)):
        dt_, sentt, logt = fighter(foes_)
        dt_.s["hit_at"] = 1000
        assert dt_.fight(1.0, 1000, ORIGIN, AHEAD) and dt_.s["fight"]["target"] == aim_, (foes_, dt_.s["fight"])
    dt_, sentt, logt = fighter([(0, 60, 3, (0.0, 3.0, 0.0), 2, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)])
    dt_.s["hit_at"] = 1000
    assert dt_.fight(1.0, 1000, ORIGIN, AHEAD) and dt_.s["fight"]["target"] == 0
    dt_.s["actors"] = [(0, 60, 3, (0.0, 3.0, 0.0), 0, 2.0), (1, 61, 3, (4.0, -2.0, 0.0), 3, 2.0)]
    assert dt_.fight(1.6, 1050, ORIGIN, AHEAD) and dt_.s["fight"]["target"] == 1, dt_.s["fight"]
    d, _, _ = fighter([])
    for tick, sight, target in ((1000, 1, 4), (1010, 0, 4), (1020, 1, 4), (1030, 0, 4), (1070, 0, 8), (1080, 1, 8),
                                (1125, 1, 8), (1140, 1, 4)):
        d.s["actors"], d.s["hit_at"] = [(4, 65, 3, (2.7, 1.0, 0.25), sight), (8, 76, 3, (4.6, -1.0, 0.25), 3)], tick
        assert d.fight(10.0, tick, ORIGIN, AHEAD) and d.s["fight"]["target"] == target, (tick, d.s["fight"])


@check
def fight_passes_over_the_hidden():
    """One that has not seen the unit for 45 ticks is passed over, a wall between them, unless it is within step_away;
    two bursts at the most until then. One whose sight is not read is fought."""
    for away, seen, fights in ((3.5, 0, False), (3.5, -1, False), (3.5, 1, True), (3.5, None, True), (2.0, 0, True)):
        d, sent, log = fighter([(0, 60, 3, (away, 0.0, 0.25), seen)])
        d.s["goal"] = level3.GOALS.index(45)
        for k in range(8):
            d.s["hit_at"] = 1000 + 8 * k
            d.fight(1.0, 1000 + 8 * k, ORIGIN, AHEAD)
        assert d.s["fight"]["on"] == fights and ("none that sees the unit" in " ".join(log)) != fights, \
                (away, seen, log)
        assert sum(l == "+0 down right-trigger" for l in sent) <= 3 or seen not in (0, -1), sent
    # seen again it is fought again, and the nearer hidden one does not hide the farther one that sees it
    dh, senth, logh = fighter([(0, 60, 3, (3.0, 0.0, 0.25), 0), (1, 60, 3, (3.8, 0.0, 0.25), 2)])
    dh.s["blind"] = {0: 900}
    assert dh.fight(1.0, 1000, ORIGIN, AHEAD) and dh.s["fight"]["target"] == 1, dh.s["fight"]
    dh.s["actors"] = [(0, 60, 3, (3.0, 0.0, 0.25), 1)]
    assert dh.fight(1.0, 1300, ORIGIN, AHEAD) and dh.s["fight"]["target"] == 0 and dh.s["blind"] == {}
    # one within step_away that has not seen it for 150 ticks is passed over too, unless the unit was hit since
    dh.s["blind"] = {0: 1000}
    for now_, hit_, over_ in ((1149, 900, False), (1150, 900, True), (1150, 1001, False)):
        dh.s["hit_at"] = hit_
        assert dh.hidden((0, 60, 3, (1.6, 0.0, 0.25), 0), 1.6, now_) == over_, (now_, hit_)
    # (a sight noted in a later game time, the level set back since, begins again)
    dh.s["blind"] = {0: 5000}
    assert not dh.hidden((0, 60, 3, (3.0, 0.0, 0.25), 0), 3.0, 1300) and dh.s["blind"] == {0: 1300}


@check
def fight_changes_weapon():
    """A dry weapon is changed for one with rounds, once in 60 ticks, and not for another dry one; the other is also
    taken after SWAP_AFTER bursts at one target, but not one without rounds for one with, and a new target begins its
    own count. Samples closer than a burst's ticks count for the ticks between them only."""
    for rounds, swaps in (((0, 40), 1), ((0, 0), 0), ((5, 40), 0), ((None, None), 0)):
        d, sent, _ = fighter([(0, 62, 3, (3.0, 0.0, 0.25), 1)])
        d.s["rounds"] = rounds
        for k in range(4):
            d.fight(1.0, 1000 + 8 * k, ORIGIN, AHEAD)
        assert sum("y-button" in l for l in sent) == swaps, (rounds, sent)
    for rounds, swaps in (((180, 0), 0), ((180, 30), 1), ((0, 0), 1), ((None, None), 1)):
        d, sent, _ = fighter([(0, 60, 3, (3.0, 0.0, 0.25))], charge=0)
        d.s["rounds"] = rounds
        for k in range(shooting.SWAP_AFTER):
            if k:
                d.s["fight"]["on_it"] = 0
            assert d.fight(1.0 + k, 1000 + 16 * k, ORIGIN, AHEAD)
        assert sum("y-button" in l for l in sent) == swaps, (rounds, sent)
    d.s["fight"]["at_it"], d.s["actors"] = 11, [(4, 60, 3, (3.0, 0.0, 0.25))]
    for tick in (1190, 1193, 1196):
        assert d.fight(5.0, tick, ORIGIN, AHEAD)
    assert abs(d.s["fight"]["at_it"] - (14 / 15.0 + 0.4)) < 0.001 and \
            sum("y-button" in l for l in sent) == 1, d.s["fight"]


@check
def aim_by_the_game_rule():
    """The aim by the game's own rule for the look stick, in a made-up fight; fire on the move; and the trigger."""
    drive = load_drive()
    assert all(w in drive.WATCHES for w in look.READS)
    # the rule from its reads: a curve of 6 values out of 8 read, the thresholds and ramps, the speeds; None unread
    curve = [0.0, 0.1, 0.2, 0.4, 0.7, 1.0]
    reads = {look.COUNT: 6, look.RAMPS[0]: struct.pack("<3f", 0.875, 0.5, 2.0),
             look.RAMPS[1]: struct.pack("<2f", 0.25, 1.5), look.SPEED: struct.pack("<2f", 100.0, 50.0),
             look.CURVE[0]: struct.pack("<4f", *curve[:4]),
             look.CURVE[1]: struct.pack("<4f", curve[4], curve[5], float("nan"), 9.0)}
    rule = look.Look.read(reads)
    assert rule and len(rule.curve) == 6 and rule.threshold == 0.875 and rule.ramps == ((0.5, 2.0), (0.25, 1.5)), rule
    assert abs(rule.share(0.5) - 0.3) < 1e-6 and abs(rule.share(1.0) - 1.0) < 1e-6 and rule.share(0.0) == 0.0
    for k in reads:
        assert look.Look.read({a: b for a, b in reads.items() if a != k}) is None, k
    assert look.Look.read({}) is None and look.Look.read(dict(reads, **{look.COUNT: 40})) is None
    # what a push turns: 100 degrees a second at full, twice that after half a second held
    assert abs(rule.turn(0, 1.0, 0.5) - 75.0) < 1e-6 and abs(rule.turn(0, 1.0, 1.0) - 175.0) < 1e-6
    assert abs(rule.turn(0, 1.0, 0.5, 0.5) - 100.0) < 1e-6 and abs(rule.turn(1, 0.8, 1.0) - 35.0) < 1e-6
    # a push for both axes, through the stick, turns the view by both
    for want in ((90.0, 0.0), (10.0, -6.0), (-3.0, 20.0), (170.0, 10.0), (0.0, -40.0)):
        v, seconds = rule.push(want[0], want[1], 0.12)
        got = ToyAim.stretched(drive, *rule.stick(*v))
        for k in (0, 1):
            turned = math.copysign(rule.turn(k, got[k], seconds), got[k])
            # (the hold's threshold is a step in what a push turns: a turn that falls into it goes a tenth too far)
            assert abs(turned - want[k]) < 0.12 * abs(want[k]) + 0.3, (want, v, got, turned)
    # a fight with it: the view is on a walking target most of the time and the trigger held then; also with the view
    # slowed by half near a target
    def share(**how):
        got = [ToyAim(drive, seed, **how).on() for seed in range(8)]
        return [sum(g[k] for g in got) / len(got) for k in (0, 1)]
    frames, aim.FRAMES = aim.FRAMES, -0.5   # (in the made-up fight a step made turns the view in the same frame)
    try:
        whole, slowed = share(), share(slow=0.5)
    finally:
        aim.FRAMES = frames
    assert whole[0] > 0.45 and whole[1] > 0.4 and slowed[1] > 0.4, (whole, slowed)
    # on the move: a push ahead under way, an enemy on the left that sees the unit: the view turns at it, the feet go on
    # the same way in the world as it turns, and the trigger is held once it is on it; nothing before a jump, in a
    # fight or at one that does not see the unit, and the trigger is let go when there is none left
    def going(**state):
        out = []
        dm = drive.Driver(out.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
        dm.look, dm.look_held, dm.now = look.Look(ToyAim.CURVE, ToyAim.THRESHOLD, ToyAim.RAMPS, ToyAim.SPEED), \
                (0.0, 0.0), 5.0
        dm.s.update(origin=(0.0, 0.0, 0.0), fa=0.0, team=1, goal=0, passed=[], view=(0.0, -3.6), rounds=(60, 0),
                    pending={"t0": 100, "n": 20, "target": (9.0, 0.0, 0.0)},
                    actors=[(3, 60, 3, (0.0, 4.0, 0.0), 2, 2.0)])
        dm.s.update(state)
        return dm, out
    dm, out = going()
    assert dm.moving(106, (0.0, 0.0, 0.0)) and out[0] == "+0 drop" and "+0 stick left 0.000 1.000" in \
        [l.replace("-0.000", "0.000") for l in out] and not any("trigger" in l for l in out), out
    turn = [l for l in out if l.startswith("+0 stick right")]
    assert len(turn) == 1 and float(turn[0].split()[3]) < -0.9 and out[-1].endswith("stick left 0 0"), out
    del out[:]
    dm.s["view"], dm.now = (90.0, -3.6), 5.4
    assert dm.moving(110, (0.0, 0.0, 0.0)) and \
            "+0 stick left 1.000 0.000" in [l.replace("-0.000", "0.000") for l in out] \
        and "+0 down right-trigger" in out and dm.s["trigger"], out
    assert not dm.face((9.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 1.0, 0.0), 111)
    del out[:]
    dm.s["actors"] = []
    assert not dm.moving(124, (0.0, 0.0, 0.0)) and out == ["+0 up right-trigger"] and not dm.s["trigger"], out
    for state in ({"pending": {"t0": 100, "n": 20, "target": (9.0, 0.0, 0.0), "careful": True}},
                  {"fight": {"on": True}}, {"actors": [(3, 60, 3, (0.0, 4.0, 0.0), 0, 2.0)]},
                  {"actors": [(3, 60, 1, (0.0, 4.0, 0.0), 3, 2.0)]}):
        dm, out = going(**state)
        assert not dm.moving(106, (0.0, 0.0, 0.0)) and not out, (state, out)
    # (nor on a way beside an edge, where the feet would follow the view off it)
    for name in levels.NO_SHOTS:
        dm, out = going(level=7, goal=level7.GOALS.index(name), actors=[(3, 60, 4, (0.0, 4.0, 0.0), 2, 2.0)])
        assert dm.goals[dm.s["goal"]] == name and not dm.moving(106, (0.0, 0.0, 0.0)) and not out, (name, out)
        dm.s["goal"] = level7.GOALS.index(4030)
        assert dm.moving(106, (0.0, 0.0, 0.0)) and out, name
    dm, out = going(rounds=(0, 40))
    assert not dm.moving(106, (0.0, 0.0, 0.0)) and out == ["+0 press y-button 4t"], out
    # a change of weapon made in a later game time (the level set back since) holds the next one back until forgotten
    dm, out = going(rounds=(0, 40), swapped=5000)
    dm.moving(106, (0.0, 0.0, 0.0))
    assert "+0 press y-button 4t" not in out, out
    dm.s["max_tick"] = 5100
    dm.set_back(5.0, 106, (0.0, 0.0, 0.0))
    del out[:]
    assert "swapped" not in dm.s and not dm.moving(107, (0.0, 0.0, 0.0)) and "+0 press y-button 4t" in out, out
    # one at arm's length, nothing left to fire and the shield gone: the feet go up to it for a blow, not away from it
    for rounds, up in (((0, 0), True), ((60, 0), False)):
        dm, out = going(rounds=rounds, pending=None, actors=[(3, 60, 3, (1.4, 0.0, 0.0), 2, 0.7)],
                        vit_now=(30.0, 70.0, 1.0, 0.1), hit_at=95, trail=[(-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)])
        dm.s["fight"] = dict(on=True, since=90, bursts=2, harm=0.0, dry=3, pushes=1, none=0, at_it=0, blows=0,
                             steps=0, dodges=0)
        dm.aim_and_fire(dm.s["fight"], 100, (0.0, 0.0, 0.0), 0.0, -3.6, 1.4, dm.s["actors"][0], dm.s["actors"])
        feet = [float(l.split()[4]) for l in out if l.startswith("+0 stick left") and not l.endswith(" 0 0")]
        assert (bool(feet) and feet[-1] > 0.9) == up, (rounds, out)
    # a weapon that uses 3 rounds in a hold of 30 ticks fires once a pull, and is pulled every PULL ticks from
    # then on, whatever the samples' times; one that uses 12 is held (an energy weapon's charge goes by
    # hundredths, 1 to 4 in as long: held)
    for used, single, energy in ((3, True, False), (12, False, False), (0, False, False), (3, False, True)):
        dm, out = going(weapon=7, rounds=(60, 0), trigger=True, energy=energy)
        g, pulls = {}, []
        for tick in range(60, 100, 4):          # (put off at each sample: nothing is told by that)
            dm.trigger(g, tick, 3)
        for tick in range(100, 260, 4):
            dm.s["rounds"] = (60 - used * ((tick - 100) // 30), 0)
            lines = dm.trigger(g, tick, 0)
            assert not dm.single() or tick > 160, tick
            if tick >= 200:
                pulls += [tick + at for at, what in lines if what.startswith("down") and at < 4]
        assert dm.single() == single, used
        starts = [k for k in pulls if k - 4 not in pulls]           # (one under way is told again at the next sample)
        assert not single and len(pulls) == 15 or {b - a for a, b in zip(starts[1:], starts[2:])} == {
            shooting.PULL} and len(starts) >= 3 and all(
            any(w.startswith("up") for _, w in dm.trigger(g, k, 0)) for k in (260, 264, 268)), (used, pulls)
    # the trigger is let go whatever ends the fight
    lines = []
    dr = drive.Driver(lines.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
    dr.s["trigger"] = True
    dr.send(["+0 drop", "+0 stick left 0 0"])
    assert lines == ["+0 drop", "+0 up right-trigger", "+0 stick left 0 0"] and not dr.s["trigger"], lines
