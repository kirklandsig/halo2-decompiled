"""Check when the driver fights, which enemy it targets and how it moves and attacks.
Start with fight_begins_and_ends for a complete fight. The next checks cover turns, steps,
blows, grenades and when to break off. The later checks cover threats near particular volumes,
target choice, enemies hidden from view and weapon changes.

An Actor is written as (record, squad, team, place, sight, left, rides), see driver/enemies.py.
Here rides defaults to False. A sight of 0 or -1 means
that it does not see the unit, None that its sight is not read. On the third level, where most checks play, the
unit is on team 1, team 2 is friendly and any other team is an enemy."""
import math
import struct

from driver import fight, geometry, look, shooting, watches
from driver.enemies import Actor
from driver.levels import level3, level7
from driver.watches import Vitality
from tests.common import AHEAD, ORIGIN, check, facing, fighter, look_pushes, walk_of


def fires(sent):
    """Whether the lines include a pull of the trigger at +0."""
    return "+0 down right-trigger" in sent


def feet(sent):
    """The walks from move stick pushes marked +0. These can include adjustments as the view turns."""
    return [walk_of(*l.split()[3:5]) for l in sent if l.startswith("+0 stick left ") and not l.endswith(" 0 0")]


@check
def fight_begins_and_ends():
    """Play a whole fight with one enemy and check what follows it.
    With one enemy in range, a recent hit or a very close enemy can start the fight.
    The rest after a fight can delay the next one.
    The driver cancels the walk and turns toward the enemy. It holds the trigger once it aims at the
    enemy and no friend blocks the shot. The fight ends when no enemy is near.
    Then check the rest after the fight, a return to an earlier tick and the stand at the end of a retreat."""
    d, sent, log = fighter([Actor(0, 60, 3, (0.0, 6.0, 0.25)), Actor(1, 61, 2, (3.0, 0.0, 0.0))])
    assert not d.fight(1.0, 100, ORIGIN, AHEAD) and not sent
    assert d.enemy(3) and not d.enemy(2) and not d.enemy(1)
    d.s.update(hit_at=5, pending={"t0": 90, "n": 60})
    assert d.fight(2.0, 110, ORIGIN, AHEAD) and "pending" not in d.s
    assert sent[:3] == ["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"], sent
    assert look_pushes(sent)[-1][0] < -0.9 and not fires(sent), sent          # (it stands on the left)
    del sent[:]
    assert d.fight(4.0, 140, ORIGIN, facing(90)) and fires(sent), sent
    del sent[:]
    d.s["actors"].append(Actor(2, 61, 2, (0.0, 3.0, 0.0)))
    assert d.fight(5.0, 150, ORIGIN, facing(90)) and not fires(sent) and "+0 up right-trigger" in sent, sent
    d.s["actors"] = [Actor(1, 61, 2, (3.0, 0.0, 0.0))]
    on = [d.fight(6.0 + k, 160 + 10 * k, ORIGIN, facing(90)) for k in range(3)]
    assert on == [True, True, False] and sent[-1] == "+0 stick right 0 0" and \
            "the fight ends (no enemy near)" in log[-1], (on, sent, log[-1])
    assert not d.fight(9.0, 200, ORIGIN, AHEAD)
    # the rest after it is cut short by a hit since its end, not by an enemy 3.5 away alone
    d.s["actors"] = [Actor(0, 60, 3, (0.0, 3.5, 0.25))]
    assert d.s["fight"]["rest_until"] == 180 + fight.REST and not d.fight(9.5, 210, ORIGIN, AHEAD)
    d.s["hit_at"] = 215
    assert d.fight(9.6, 220, ORIGIN, AHEAD) and "a fight begins" in " ".join(log[-2:]), log[-2:]
    d.fight_end(230, "the test")
    # A return to an earlier tick clears the fight and hit recorded after that tick.
    d.s["fight"].update({"on": True, "since": 5000, "said": 5040})
    d.s["hit_at"] = 5050
    d.s["actors"] = [Actor(0, 60, 3, (0.0, 6.0, 0.25))]
    assert not d.fight(9.65, 240, ORIGIN, AHEAD) and "hit_at" not in d.s and "on" not in d.s["fight"] and \
            sent[-1] == "+0 stick right 0 0"
    # at a retreat's end, still hit: shield() says that the unit stands there, and a fight with stand set needs no rest
    d.s.update(vitality=Vitality(1.0, 1.0, 1.0, 0.3), retreat=250, retreat_path=[])
    assert d.shield(9.66, 260, ORIGIN, AHEAD) and d.s["retreat_stood"] == 260
    d.s["hit_at"], d.s["fight"]["rest_until"] = 255, 900
    assert not d.fight(9.67, 260, ORIGIN, AHEAD) and d.fight(9.67, 260, ORIGIN, AHEAD, True)


@check
def fight_turns_both_ways_at_once():
    """Check that the driver aims up or down before it fires.
    The enemy may be above the unit, or the walk may leave the view tilted far up or down.
    The driver holds its fire until the view is on the target."""
    for place, looks, up in (((2.4, 0.0, 2.55), 0.0, 1), ((3.0, 0.0, 0.25), 50.0, -1), ((3.0, 0.0, 0.25), -70.0, 1)):
        d, sent, _ = fighter([Actor(0, 62, 3, place)])
        assert d.fight(1.0, 1000, ORIGIN, facing(0, looks)) and look_pushes(sent)[-1][1] * up > 0.3 and not fires(sent), \
                (place, looks, sent)
    assert d.fight(1.1, 1004, ORIGIN, AHEAD) and fires(sent), sent


@check
def fight_steps():
    """A step back from an enemy at arm's length, to the side after one that moved nothing; under fire from side to
    side; and past a friend that stood in the line for 30 ticks, to the other side when the first step moved nothing."""
    d, sent, _ = fighter([Actor(0, 60, 3, (-1.5, 0.0, 0.25))])
    assert d.fight(1.0, 1000, ORIGIN, AHEAD) and feet(sent)[-1] == (0.0, 1.0) and \
            d.s["fight"]["step"]["t0"] == 1000, sent
    assert d.fight(1.1, 1032, ORIGIN, facing(150)) and d.s["fight"]["blocked"] == 1 and len(feet(sent)) == 2, sent
    d.fight_end(1040, "the test")
    assert sent[-4:] == ["+0 drop", "+0 up right-trigger", *look.LET_GO[1:]], sent
    assert d.fight(1.2, 1300, ORIGIN, facing(150)) and "step" in d.s["fight"]
    d.fight_end(1301, "the shield is low")
    assert sent[-1] == "+0 stick right 0 0", "a retreat's first push is taken back"
    d, sent, _ = fighter([Actor(0, 60, 3, (6.0, 0.0, 0.25))])
    d.s["hit_at"] = 1000
    for tick, y in ((1000, 0.0), (1016, -1.0), (1032, 0.0)):
        assert d.fight(tick / 30.0, tick, (0.0, y, 0.0), AHEAD)
    sides = [x for x, _ in feet(sent)]
    assert len(sides) == 3 and all(abs(x) > 0.9 for x in sides) and sides[0] * sides[1] < 0.0, sides
    d, sent, _ = fighter([Actor(0, 60, 3, (6.0, 0.0, 0.25)), Actor(1, 20, 2, (2.5, 0.0, 0.25))])
    d.s["hit_at"] = 880
    for tick, step in ((1000, None), (1016, None), (1031, (1.0, 0.0)), (1042, None), (1048, (-1.0, 0.0))):
        del sent[:]
        assert d.fight(1.0, tick, ORIGIN, AHEAD) and feet(sent) == ([step] if step else []), (tick, sent)


@check
def step_back_turns():
    """A blocked retreat tries both sides and cycles back to the first turn. A clear step resets the cycle."""
    d, _, _ = fighter([])
    f = {"steps": 0}
    for attempt, degrees in enumerate((0, 90, -90, 0, 0, 90)):
        tick = 10 * attempt
        d.step_back(f, (-1.0, 0.0, 0.0), ORIGIN, tick)
        assert math.degrees(f["step"]["way"]) == degrees, f
        d.step_over(f, ORIGIN if attempt < 5 else AHEAD, tick + 10)
    assert f["blocked"] == 0, f


@check
def fight_step_ends():
    """The stick is let go of in the first look after a step under fire that no other follows, and only there: each look
    takes back what the one before it had still to send, the step's own end too. In the rows, moves is True for a push
    of the move stick, False for the stick let go, and None for no line of that stick."""
    d, sent, _ = fighter([Actor(0, 60, 3, (6.0, 0.0, 0.25))])
    for tick, hit, moves in ((1000, 1000, True), (1008, 1000, True), (1017, 880, False), (1021, 880, None)):
        d.s["hit_at"] = hit
        del sent[:]
        assert d.fight(tick / 30.0, tick, ORIGIN, AHEAD), sent
        while "+0 drop" in sent:
            del sent[:sent.index("+0 drop") + 1]
        now = [l for l in sent if l.startswith("+0 stick left ")]
        assert len(now) == (moves is not None) and bool(feet(now)) == bool(moves), (tick, sent)


@check
def friend_interrupts_dodge():
    """Cancel a dodge when a friend blocks the shot and retry a side step after half the original wait."""
    foe = Actor(0, 60, 3, (6.0, 0.0, 0.25))
    d, _, _ = fighter([foe])
    f = {"steps": 0, "step": {"dodge": True}}
    for tick, moves in ((100, 0), (129, 0), (130, 1), (144, 1), (145, 2)):
        if tick > 100:
            d.step_over(f, ORIGIN, tick)
        d.feet(f, tick, ORIGIN, 0.0, 6.0, foe, False, 1)
        assert f["steps"] == moves and ("step" in f) == (tick in (130, 145)), (tick, f)


@check
def burst_fractions():
    """Check how much each sample adds to the counters that measure time in bursts.
    A sample adds at most one full burst. A repeated or earlier tick adds nothing to these counters."""
    d, _, _ = fighter([])
    d.s["fresh"] = 5
    f = {"bursts": 0}
    for tick, total in ((100, 1), (106, 1.4), (106, 1.4), (103, 1.4), (150, 2.4)):
        d.count_burst(f, tick)
        assert all(f[k] == total for k in ("at_it", "on_it", "worked", "dry"))
        assert d.s["fresh_bursts"] == total


@check
def fight_steps_on_known_floor():
    """Before a goal with an edge near a step back goes only where the unit has walked: straight back, else to a side of
    it, else none; and so one past a friend. Before any other goal straight back, whatever the trail."""
    for goal, trail, way in ((35, (-0.6, 0.0), 180.0), (35, (0.0, 0.6), 90.0), (35, (3.0, 0.0), None),
                             (40, (3.0, 0.0), 180.0)):
        d, _, _ = fighter([])
        d.s.update({"goal": level3.GOALS.index(goal), "trail": [trail + (0.0,)]})
        f = {"steps": 0}
        d.step_back(f, (1.0, 0.0, 0.0), ORIGIN, 1000)
        if way is None:
            assert "step" not in f, (goal, trail, f)
        else:
            assert "step" in f, (goal, trail, f)
            degrees = math.degrees(f["step"]["way"])
            assert abs(geometry.half_turn(degrees - way)) < 0.01, (goal, trail, f)
        assert d.footing(ORIGIN, 0.0) == (goal == 40)
    # past a friend to one side, to the other where only that one has a footing, or not at all
    d.s["goal"] = level3.GOALS.index(35)
    # Even for a wide dodge, test the trail at the ordinary step distance of 0.6.
    for x, z, safe in ((0.1, 0.6, True), (0.09, 0.6, False), (0.1, -0.61, False)):
        d.s["trail"] = [(x, 0.0, z)]
        assert d.footing(ORIGIN, 0.0, 1.15) == safe
    for y, way in ((-0.6, -90.0), (0.6, 90.0), (3.0, None)):
        d.s["trail"], f = [(0.0, y, 0.0)], {"steps": 0}
        d.step_past(f, 1000, ORIGIN, 0.0)
        assert f["held"] == 985 and (round(math.degrees(f["step"]["way"]), 6) if "step" in f else None) == way, (y, f)


@check
def fight_blows():
    """Check when the driver strikes an enemy and when it moves closer for a blow.
    It strikes an enemy in front and in reach once every 25 ticks and fires bursts between blows.
    After enough full bursts with little damage, it can move closer if the enemy has at most 0.7
    of body and shield left or its strength is unknown. With both weapons empty it normally
    goes at once. It waits if a weapon it just picked up may still fire. With empty guns and prior
    damage in the fight, it waits for two bursts without further damage unless the usual burst
    count already allows an approach.
    If at least three targets count as seeing the unit, it moves in only when the driver counts
    the weapons as dry or the unit holds a blade worth keeping.
    With that blade it can also move in without waiting for the two bursts."""
    d, sent, _ = fighter([Actor(0, 60, 3, (1.0, 0.0, 0.25))], step_away=0)
    for tick, blow in ((1000, True), (1010, False), (1026, True)):
        del sent[:]
        assert d.fight(1.0, tick, ORIGIN, AHEAD) and \
                ("+0 press b-button 4t" in sent) == blow != fires(sent), (tick, sent)
    d, sent, log = fighter([Actor(0, 60, 3, (3.0, 0.0, 0.25))])
    d.s.update(vitality=Vitality(30.0, 70.0, 1.0, 1.0), hit_at=880)
    for k in range(5):
        assert d.fight(1.0, 1000 + 16 * k, ORIGIN, AHEAD)
    assert (0.0, 1.0) in feet(sent) and "up to it" in " ".join(log), sent
    d.s["actors"] = [Actor(0, 60, 3, (1.2, 0.0, 0.25))]
    assert d.fight(1.0, 1080, ORIGIN, AHEAD) and "+0 press b-button 4t" in sent, sent[-6:]
    for rounds, fresh, goes in (((0, 0), None, True), ((0, 12), None, False), ((9, 0), None, False),
                                ((0, 0), 5, False)):
        d, sent, log = fighter([Actor(0, 60, 3, (3.0, 0.0, 0.25))])
        d.s.update({"vitality": Vitality(30.0, 70.0, 1.0, 1.0), "hit_at": 880, "rounds": rounds, "weapon": 5, "fresh": fresh})
        assert d.fight(1.0, 1000, ORIGIN, AHEAD) and ("both weapons dry" in " ".join(log)) == goes == (
                (0.0, 1.0) in feet(sent)), (rounds, sent)
    for others, rounds, goes in ((0, (90, 30), True), (1, (90, 30), True), (2, (90, 30), False), (2, (0, 0), True)):
        d, sent, log = fighter([Actor(0, 60, 3, (4.0, 0.0, 0.25), 3, 0.7)] + [Actor(1 + k, 61, 3, (6.0, 2.0 + k, 0.25), 3, 2.0)
                                                                         for k in range(others)])
        d.s.update({"vitality": Vitality(30.0, 70.0, 1.0, 0.9), "hit_at": 880, "rounds": rounds})
        assert d.fight(1.0, 1000, ORIGIN, AHEAD)
        d.s["fight"]["worked"] = 50
        d.fight(1.1, 1016, ORIGIN, AHEAD)
        assert ("up to it for a blow" in " ".join(log)) == goes, (others, rounds, log)
    # With both weapons dry and some harm done before, by a grenade for example, the unit goes up to the enemy only
    # after two bursts without harm. The enemy is not left alone then.
    d, sent, log = fighter([Actor(0, 60, 3, (4.0, 0.0, 0.25), 3, 2.0)])
    d.s.update({"vitality": Vitality(30.0, 70.0, 1.0, 0.9), "hit_at": 880, "rounds": (0, 0)})
    assert d.fight(1.0, 1000, ORIGIN, AHEAD)
    for tick, dry, charges in ((1012, 1, 0), (1024, 5, 1)):
        d.s["fight"].update(harm=0.8, dry=dry, charges=0, step=None, worked=0)
        d.fight(1.1, tick, ORIGIN, AHEAD)
        assert d.s["fight"]["charges"] == charges and "left alone" not in " ".join(log), (tick, log, d.s["fight"])


@check
def fight_throws():
    """A grenade at two enemies together, once in 90 ticks; none with a friend beside them."""
    two = [Actor(0, 60, 3, (4.0, 0.0, 0.25)), Actor(3, 60, 3, (5.0, 0.5, 0.25))]
    for friend, throws in (([], 1), ([Actor(1, 20, 2, (4.5, 1.5, 0.25))], 0)):
        d, sent, _ = fighter(two + friend)
        d.s["hit_at"] = 880
        for k in range(4):
            assert d.fight(1.0, 1000 + 16 * k, ORIGIN, AHEAD)
        assert sum("press left-trigger 4t" in l for l in sent) == throws, (friend, sent)


@check
def fight_that_does_no_harm_ends():
    """The driver breaks off a fight after a spell without damaging the enemy if the shield holds and no enemy is
    close. It keeps fighting where the wait ends with the enemies beaten. Recent damage to the target triples
    the fight's time limit."""
    for away, shield, ends in ((3.0, 1.0, True), (3.0, 0.7, False), (2.0, 1.0, False)):
        d, _, log = fighter([Actor(0, 60, 3, (away, 0.0, 0.25))])
        d.s["vitality"], d.s["hit_at"] = Vitality(30.0, 70.0, 1.0, shield), 1000
        assert d.fight(1.0, 1000, ORIGIN, AHEAD) and d.fight(1.0, 1149, ORIGIN, AHEAD)
        assert d.fight(1.0, 1150, ORIGIN, AHEAD) != ends and ("the shield holds" in log[-1]) == ends, log[-2:]
    d, _, log = fighter([])
    d.s["vitality"], d.s["hit_at"] = Vitality(30.0, 70.0, 1.0, 1.0), 1000
    for tick, left in ((1000, 2.0), (1100, 1.8), (1200, 1.8), (1249, 1.8)):
        d.s["actors"] = [Actor(0, 60, 3, (3.0, 0.0, 0.25), 3, left)]
        assert d.fight(1.0, tick, ORIGIN, AHEAD), (tick, log[-1])
    assert not d.fight(1.0, 1250, ORIGIN, AHEAD) and "the shield holds" in log[-1], log[-1]
    d, _, _ = fighter([Actor(0, 60, 3, (5.5, 0.0, 0.25))])
    d.s["vitality"], d.s["goal"] = Vitality(30.0, 70.0, 1.0, 1.0), level3.GOALS.index(45)
    assert all(d.fight(1.0, tick, ORIGIN, AHEAD) for tick in (1000, 1149, 1300))
    for harms in (False, True):
        d, _, log = fighter([Actor(1, 60, 3, (4.0, 0.0, 0.25), 3, 1.0)])
        d.s["hit_at"] = 990
        assert d.fight(1.0, 1000, ORIGIN, AHEAD)
        d.s["hit_at"] = 1000 + fight.MOST
        d.s["fight"]["harm_at"] = 980 + fight.MOST if harms else -10000
        d.fight(2.0, 1010 + fight.MOST, ORIGIN, AHEAD)
        assert d.s["fight"]["on"] == harms, (harms, log)


@check
def fight_begins_at_arms_length():
    """The rest after a fight is over at once if the first enemy in target order is within 3, hit or not."""
    for away, on in ((2.8, True), (3.8, False)):
        d, _, log = fighter([Actor(0, 60, 3, (away, 0.0, 0.25))])
        d.s["fight"] = {"on": True, "since": 900, "bursts": 0, "pushes": 0, "blows": 0, "steps": 0,
                        "dodges": 0, "foes0": 0}
        d.fight_end(1000, "the test")
        assert d.fight(1.0, 1050, ORIGIN, AHEAD) == on, log[-2:]


@check
def fight_begins_before_a_hit():
    """Three enemies in range that see the unit begin a fight before the first hit; two, or three of whom one does not
    see it, do not."""
    for sights, begun in (((3, 2, 1), True), ((3, 2), False), ((3, 2, 0), False), ((3, 2, -1), False),
                          ((3, 2, None), False)):
        d, _, log = fighter([Actor(k, 13, 3, (5.8 + k, 0.5 * k, 0.0), sight) for k, sight in enumerate(sights)])
        assert bool(d.fight(1.0, 1000, ORIGIN, AHEAD)) == begun, (sights, log)


@check
def samples_come_quicker():
    """Samples come at the run's shortest interval in a fight, and for 150 ticks after an enemy within 12 saw the unit.
    Otherwise they come every second here. An enemy whose sight is not read does not count."""
    d, _, _ = fighter([Actor(k, 13, 3, (5.8 + k, 0.5 * k, 0.0), 3) for k in range(3)])
    d.sampler = type("Every", (), {"every": 0.12})()

    def every(tick):
        d.sample_rate(tick)
        return d.sampler.every
    assert every(1000) == 1.0
    assert d.fight(1.0, 1000, ORIGIN, AHEAD) and every(1000) == 0.12
    row = watches.actor_specs(0)
    d.s["fight"] = {}
    d.actors(1100, {watches.TEAM: 1, row.used: 1, row.squad: 13, row.place: struct.pack("<3f", 11.0, 0.0, 0.0),
                    row.team: 3}, ORIGIN, AHEAD)
    assert "seen_at" not in d.s, d.s
    d.s["seen_at"] = 1090
    assert [every(tick) for tick in (1100, 1300)] == [0.12, 1.0]


@check
def fight_leaves_alone():
    """An enemy that stands still under eight full bursts with no recent hit on the unit is left alone while it stays there.
    Once it counts as an enemy again it gets eight more. One that has moved is fought again."""
    d, sent, log = fighter([Actor(0, 60, 3, (3.0, 0.0, 0.25))])
    d.s["goal"] = level3.GOALS.index(45)
    for k in range(8):
        assert d.fight(1.0, 1000 + 16 * k, ORIGIN, AHEAD)
    assert d.fight(1.0, 1128, ORIGIN, AHEAD) and "left alone" in log[-1], log[-2:]
    del sent[:]
    for k in range(3):
        d.fight(1.0, 1140 + 10 * k, ORIGIN, AHEAD)
    assert not d.s["fight"]["on"] and not fires(sent) and not d.fight(1.0, 1500, ORIGIN, AHEAD), sent
    d.s.pop("left_alone")                   # (as forget_spent does with nobody else to go to: it is an enemy again)
    for k in range(8):
        assert d.fight(1.0, 1600 + 16 * k, ORIGIN, AHEAD) and "left_alone" not in d.s, k
    assert d.fight(1.0, 1728, ORIGIN, AHEAD) and "left alone" in log[-1], log[-2:]
    d.s["actors"] = [Actor(0, 60, 3, (3.0, 1.0, 0.25))]
    assert d.fight(1.0, 1740, ORIGIN, AHEAD)


@check
def fight_passes_over_one_past_harm():
    """An enemy whose body and shield together are just above zero is no target. A script or its model may keep it
    alive, so the fight goes to the next one. One with nothing left at all is on its way out of the list and stays a target until
    then. One whose body and shield could not be read stays a target too."""
    d, _, _ = fighter([])
    for left, target in ((0.0001, 1), (0.1, 0), (0.0, 0), (None, 0)):
        d.s["actors"] = [Actor(0, 60, 3, (3.0, 0.0, 0.0), 3, left), Actor(1, 60, 3, (5.0, 0.0, 0.0), 3, 1.0)]
        foes, _, _ = d.fight_with(1000, ORIGIN, {})
        assert foes[0].actor.record == target, (left, foes)


@check
def left_alone_until_it_hits():
    """A hit makes the nearest enemy that sees the unit an enemy again if left alone nearby, not one far off."""
    for far, sight, again in ((2.9, 3, True), (6.0, 3, False), (2.9, 0, False)):
        there = far, 0.0, 0.0
        d, _, _ = fighter([Actor(7, 22, 3, there, sight, 0.07), Actor(8, 23, 3, (8.0, 0.0, 0.0), 2, 1.0)])
        d.s.update(left_alone={7: there}, vitality=Vitality(1, 1, 1.0, 1.0))
        assert not d.hit(100, ORIGIN) and 7 in d.s["left_alone"]
        d.s["vitality"] = Vitality(1, 1, 1.0, 0.9)
        assert d.hit(104, ORIGIN) and (7 not in d.s["left_alone"]) == again, (far, sight)


@check
def fight_leaves_one_it_does_not_lower():
    """One whose body and shield four full bursts do not lower is left alone while it stays there; one they lower is
    fought on. Those four bursts do not put aside one within step_away, nor one within 5.0 that sees the unit just hit."""
    for away, falls, stays, hit in ((3.5, 0.0, False, False), (5.5, 0.0, False, True), (3.5, 0.0, True, True),
                                     (3.5, 0.05, True, True), (2.0, 0.0, True, True)):
        d, _, log = fighter([Actor(0, 60, 3, (away, 0.0, 0.25), 1, 2.0)], charge=0, step_away=2.2)
        d.s["goal"] = level3.GOALS.index(45)
        for k in range(7):
            d.s["hit_at"] = 1000 + 16 * k if hit else 930
            d.s["actors"] = [Actor(0, 60, 3, (away, 0.0, 0.25), 1, 2.0 - falls * k)]
            d.fight(1.0, 1000 + 16 * k, ORIGIN, AHEAD)
        assert ("lost nothing to 4 full bursts" in " ".join(log)) != stays, (away, falls, hit, log)
        assert (0 in d.s.get("left_alone", {})) != stays
        if falls:
            assert abs(d.s["fight"]["harm"] - 0.3) < 1e-6, d.s["fight"]


def before_volume(goal, actors, **more):
    """A driver on the way to a volume of the third level, with these actors about, and its log."""
    d, _, log = fighter(actors)
    d.s.update(goal=level3.GOALS.index(goal), **more)
    return d, log


@check
def fight_before_volume_42():
    """Check that the driver fights an enemy on the same floor on the way to volume 42.
    It walks past an enemy 2.4 units above it there but fights that enemy on the way to volume 43.
    It never moves closer for a blow when the enemy is too high to reach."""
    for goal, height, fights in ((42, 2.4, False), (42, 0.25, True), (43, 2.4, True)):
        d, log = before_volume(goal, [Actor(0, 62, 3, (2.4, 0.0, height))], hit_at=1000, vitality=Vitality(30.0, 70.0, 1.0, 1.0),
                               devices={445: 1.0})
        assert bool(d.fight(1.0, 1000, ORIGIN, AHEAD)) == fights, (goal, height)
        for k in range(1, 7):
            d.fight(1.0, 1000 + 16 * k, ORIGIN, facing(0, 42) if height > 1.0 else AHEAD)
        assert ("up to it" in " ".join(log)) == (height < 1.0), (goal, height, log)


@check
def fight_before_volume_43():
    """An enemy 5 away begins a fight on the way to volume 43 but not 27, and there not one of script 346's squads,
    which cannot die before the doors past volume 42 open."""
    shut, opens = {}, {445: 0.1, 446: 0.3}
    for goal, squad, doors, fights in ((27, 60, shut, False), (43, 60, shut, True), (43, 62, shut, False),
                                       (43, 62, opens, True)):
        d, _ = before_volume(goal, [Actor(0, squad, 3, (5.0, 0.0, 0.25))], devices=doors)
        assert bool(d.fight(1.0, 1000, ORIGIN, AHEAD)) == fights, (goal, squad, doors)


@check
def fight_before_volume_21():
    """One 5.0 over the unit begins a fight before volume 21, whose group flies, and before no other."""
    for goal, fights in ((21, True), (35, False)):
        d, log = before_volume(goal, [Actor(1, 89, 3, (3.0, 0.0, 5.0), 3, 1.0)], hit_at=990)
        assert bool(d.fight(1.0, 1000, ORIGIN, AHEAD)) == fights, (goal, log)


@check
def fight_target():
    """The target is the nearest enemy that sees the unit, whatever stands nearer and does not; one within step_away
    comes first all the same. The last one is kept while no other is much nearer."""
    d, _, _ = fighter([Actor(0, 60, 3, (7.0, 0.0, 0.25)), Actor(5, 62, 3, (6.0, 1.0, 0.25))])
    d.s.update(hit_at=295, fight={"target": 0})
    assert d.fight(9.7, 300, ORIGIN, AHEAD) and d.s["fight"]["target"] == 0
    d.s["actors"].append(Actor(6, 62, 3, (-2.5, 0.0, 0.25)))
    assert d.fight(9.8, 310, ORIGIN, AHEAD) and d.s["fight"]["target"] == 6

    def make_foes(near_sight, far_sight, distance=3.0):
        """Place the nearer enemy to the left and the farther one ahead on the right."""
        return [Actor(0, 60, 3, (0.0, distance, 0.0), near_sight, 2.0),
                Actor(1, 61, 3, (4.0, -2.0, 0.0), far_sight, 2.0)]

    for foes, aim in ((make_foes(0, 3), 1), (make_foes(0, 3, distance=1.5), 0), (make_foes(0, 0), 0)):
        d, _, _ = fighter(foes)
        d.s["hit_at"] = 1000
        assert d.fight(1.0, 1000, ORIGIN, AHEAD) and d.s["fight"]["target"] == aim, (foes, d.s["fight"])
    foes = make_foes(2, 3)
    d, _, _ = fighter(foes)
    d.s["hit_at"] = 1000
    assert d.fight(1.0, 1000, ORIGIN, AHEAD) and d.s["fight"]["target"] == 0, (foes, d.s["fight"])
    d.s["actors"] = make_foes(0, 3)
    assert d.fight(1.6, 1050, ORIGIN, AHEAD) and d.s["fight"]["target"] == 1, d.s["fight"]


@check
def fight_target_kept():
    """The target counts as seeing the unit for 40 ticks after it last did, and a new one is favored for 60 ticks."""
    d, _, _ = fighter([])
    for tick, sight, target in ((1000, 1, 4), (1010, 0, 4), (1020, 1, 4), (1030, 0, 4), (1070, 0, 8), (1080, 1, 8),
                                (1125, 1, 8), (1140, 1, 4)):
        d.s["actors"], d.s["hit_at"] = [Actor(4, 65, 3, (2.7, 1.0, 0.25), sight), Actor(8, 76, 3, (4.6, -1.0, 0.25), 3)], tick
        assert d.fight(10.0, tick, ORIGIN, AHEAD) and d.s["fight"]["target"] == target, (tick, d.s["fight"])


@check
def fight_sight_belongs_to_one_target():
    """An enemy that never saw the unit gets no grace from the previous target."""
    enemy = Actor(4, 65, 3, (3.0, 0.0, 0.0), 1)
    d, _, _ = fighter([enemy])
    assert d.fight(1.0, 1000, ORIGIN, AHEAD)
    d.s["actors"] = [enemy._replace(record=5, sight=0)]
    assert d.fight(1.1, 1003, ORIGIN, AHEAD) and d.s["fight"]["target"] == 5
    foes, seeing, _ = d.fight_with(1006, ORIGIN, d.s["fight"])
    assert foes and not seeing, seeing


@check
def fight_passes_over_the_hidden():
    """One that has not seen the unit for 45 ticks is passed over, a wall between them, unless it is within step_away;
    no more shots once two full bursts count against it. One whose sight is not read is fought."""
    for away, seen, fights in ((3.5, 0, False), (3.5, -1, False), (3.5, 1, True), (3.5, None, True), (2.0, 0, True)):
        d, sent, log = fighter([Actor(0, 60, 3, (away, 0.0, 0.25), seen)])
        d.s["goal"] = level3.GOALS.index(45)
        for k in range(8):
            d.s["hit_at"] = 1000 + 8 * k
            d.fight(1.0, 1000 + 8 * k, ORIGIN, AHEAD)
        assert d.s["fight"]["on"] == fights and ("none that sees the unit" in " ".join(log)) != fights, \
                (away, seen, log)
        assert sum(l == "+0 down right-trigger" for l in sent) <= 3 or seen not in (0, -1), sent


@check
def fight_goes_on_with_one_seen_again():
    """The nearer hidden one does not hide the farther one that sees the unit, and is fought once it sees it again. One
    within step_away that has not seen it for 150 ticks is passed over too, unless the unit has taken a hit in the
    last 150 ticks. A sight noted in a later game time, the level set back since, begins again."""
    d, _, _ = fighter([Actor(0, 60, 3, (3.0, 0.0, 0.25), 0), Actor(1, 60, 3, (3.8, 0.0, 0.25), 2)])
    d.s["blind"] = {0: 900}
    assert d.fight(1.0, 1000, ORIGIN, AHEAD) and d.s["fight"]["target"] == 1, d.s["fight"]
    d.s["actors"] = [Actor(0, 60, 3, (3.0, 0.0, 0.25), 1)]
    assert d.fight(1.0, 1300, ORIGIN, AHEAD) and d.s["fight"]["target"] == 0 and d.s["blind"] == {}
    d.s["blind"] = {0: 1000}
    for now, hit, over in ((1149, 900, False), (1150, 900, True), (1150, 1001, False)):
        d.s["hit_at"] = hit
        assert d.hidden(Actor(0, 60, 3, (1.6, 0.0, 0.25), 0), 1.6, now) == over, (now, hit)
    d.s["blind"] = {0: 5000}
    assert not d.hidden(Actor(0, 60, 3, (3.0, 0.0, 0.25), 0), 3.0, 1300) and d.s["blind"] == {0: 1300}


@check
def one_waited_for_is_not_hidden():
    """Whom the seventh level's end waits for is fought at arm's length though he has not seen the unit for long; not
    from farther off, and nobody else."""
    d, _, _ = fighter([], face=-1)
    d.s.update(level=7, goal=level7.GOALS.index("boss7"), hit_at=0)
    for squad, away, over in ((135, 1.0, False), (135, 1.8, True), (136, 1.0, True)):
        d.s["blind"] = {0: 1000}
        assert d.hidden(Actor(0, squad, 6, (away, 0.0, 0.25), 0), away, 5000) == over, (squad, away)


@check
def fight_changes_weapon():
    """A dry weapon is changed for one with rounds once in 60 ticks. After SWAP_AFTER full bursts at one target the
    other is taken even with both dry, but not one without rounds for one with. A new target begins its own count.
    Samples closer than a burst's ticks count for the ticks between them only."""
    for rounds, swaps in (((0, 40), 1), ((0, 0), 0), ((5, 40), 0), ((None, None), 0)):
        d, sent, _ = fighter([Actor(0, 62, 3, (3.0, 0.0, 0.25), 1)])
        d.s["rounds"] = rounds
        for k in range(4):
            d.fight(1.0, 1000 + 8 * k, ORIGIN, AHEAD)
        assert sum("y-button" in l for l in sent) == swaps, (rounds, sent)
    for rounds, swaps in (((180, 0), 0), ((180, 30), 1), ((0, 0), 1), ((None, None), 1)):
        d, sent, _ = fighter([Actor(0, 60, 3, (3.0, 0.0, 0.25))], charge=0)
        d.s["rounds"] = rounds
        for k in range(shooting.SWAP_AFTER):
            if k:
                d.s["fight"]["on_it"] = 0
            assert d.fight(1.0 + k, 1000 + 16 * k, ORIGIN, AHEAD)
        assert sum("y-button" in l for l in sent) == swaps, (rounds, sent)
    d.s["fight"]["at_it"] = shooting.SWAP_AFTER - 1
    d.s["actors"] = [Actor(4, 60, 3, (3.0, 0.0, 0.25))]
    last_burst = d.s["fight"]["burst"]
    for tick in (1190, 1193, 1196):
        assert d.fight(5.0, tick, ORIGIN, AHEAD)
        assert abs(d.s["fight"]["at_it"] - (tick - last_burst) / shooting.HOLD) < 0.001, d.s["fight"]
    assert sum("y-button" in l for l in sent) == 1, d.s["fight"]


@check
def feet_relative_to_yaw():
    """Check that a step and a walking shot push the stick the same way and release it at their own times.
    For an estimated horizontal turn of more than 5 degrees, the driver schedules stick adjustments
    every other tick to keep the unit walking straight.
    Without these adjustments the unit can follow a curve and walk off a bridge."""
    d, _, _ = fighter([])
    d.s["pending"] = {"t0": 100, "n": 7, "target": AHEAD}
    f = {"step": {"t0": 100, "way": 0.0}}
    right = (0, "stick left 1.000 0.000")
    still, turns = (90.0, 90.0, 3), (0.0, 90.0, 3)
    assert d.step_lines(f, 103, still) == [right, (7, "stick left 0 0")]
    assert d.walk_on(103, ORIGIN, still) == [right, (4, "stick left 0 0")]
    assert d.walk_on(107, ORIGIN, still) == [(0, "stick left 0 0")]
    lines = d.step_lines(f, 103, turns)
    assert [k for k, _ in lines] == [0, 2, 4, 7] and lines[0] != lines[1] != lines[2] == (4, right[1]), lines


@check
def short_hunt_restarts_idle_time():
    """Even a hunt between two nearby idle samples restarts the 300 ticks before a retry."""
    ignored = Actor(4, 60, 3, (4.0, 0.0, 0.0))
    d, _, _ = fighter([ignored])
    d.s["left_alone"] = {ignored.record: ignored.place}
    for tick in range(1000, 1300, 50):
        d.forget_spent(tick)
    d.s["actors"].append(Actor(5, 61, 3, (6.0, 0.0, 0.0)))
    assert d.hunt(1.0, 1275, ORIGIN, AHEAD, 10.0)
    d.s["actors"] = [ignored]
    for tick in range(1300, 1600, 50):
        assert not d.hunt(2.0, tick, ORIGIN, AHEAD, 10.0)
        d.forget_spent(tick)
        assert d.left_alone(ignored), tick
    d.forget_spent(1600)
    assert not d.left_alone(ignored)


@check
def hunt_after_half_a_unit():
    """Check how far an ignored enemy must move to become a target again.
    Half a unit is too little. A move of 0.51 units is enough."""
    enemy = Actor(0, 60, 3, AHEAD)
    d, _, _ = fighter([enemy])
    assert d.to_hunt(ORIGIN, 5) == [enemy]
    d.s["left_alone"] = {enemy.record: (1, 0, 0.5)}
    assert not d.to_hunt(ORIGIN, 5)
    d.s["left_alone"][enemy.record] = (1, 0, 0.51)
    assert d.to_hunt(ORIGIN, 5) == [enemy]
