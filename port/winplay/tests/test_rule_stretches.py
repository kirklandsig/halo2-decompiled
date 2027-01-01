"""port/winplay/tests/test_rule_stretches.py: driver_rules/stretches.py: the stretches that are run, cleared or waited for,
and the places that are kept to."""

from types import SimpleNamespace

from winplay.driver_rules import stretches
from winplay.driver_rules.boarding import Boarding
from winplay.driver_rules.stretches import Stretches
from winplay.tests.arms_worlds import SWARM, Actor, Nearest
from winplay.tests.rule_worlds import HALL, HERE, PLAIN, YARD, driver_with_rules
from winplay.tests.support import check
from winplay.tests.test_rule_boarding import decisions


def tried(d, tick, *foes, pos=HERE):
    """Place each foe at its (squad, position) and return four decisions for this tick.
    In order, they are retreat for shields, fight, take a weapon and wait after a checkpoint restore."""
    d.s["actors"] = [Actor(8 + i, squad, 3, place, 3, 1.0) for i, (squad, place) in enumerate(foes)]
    return decisions(d, tick, pos)


def walked(d, *looks):
    """Play each (tick, position, goal) through later_walk and return the calls that reach the stand-in driver."""
    d.calls[:] = []
    for tick, at, goal in looks:
        d.later_walk(0.0, tick, {}, at, HERE, goal)
    return list(d.calls)


@check
def stretches_run():
    """While running, skip fights, retreats and weapon pickups. Fight an enemy within arm's reach only when stuck, and no
    small creature even then.
    Check that the yard rule applies only below its height limit and that other goals keep normal behavior."""
    near, at_arm = (156, (3.0, 0.0, 0.0)), (156, (1.0, 0.0, 0.0))
    d = driver_with_rules(Stretches, goal=HALL, fight={"on": True}, retreat=5)
    assert tried(d, 65, near) == (False, False, False, True) and d.calls == ["end", "stand"] and "retreat" not in d.s, d.calls
    d.s["later_way"] = {"best": Nearest(1, 2.0, 66)}
    assert [tried(d, 66 + k, at_arm)[1] for k in (1, stretches.HELD)] == [False, True], "held up, and it does nothing"
    assert not tried(d, 67 + stretches.HELD, (SWARM, (1.0, 0.0, 0.0)))[1], "it stops for a creature"
    assert tried(driver_with_rules(Stretches, goal=PLAIN), 70, near) == (True,) * 4
    for over, runs in ((1.0, False), (-1.0, True)):
        d = driver_with_rules(Stretches, goal=YARD)
        assert tried(d, 70, near, pos=(0.0, 0.0, stretches.BELOW[d.goals[YARD]] + over))[0] is not runs, over


@check
def stretches_arms_first():
    """A unit that has next to nothing left to fire fetches a weapon that it has found before it runs, but not under fire.
    While it runs it leaves what lies about."""
    found = (77, (4.0, 0.0, 0.0), 100)
    for rounds, loose, hit, runs in (((3, 0), found, False, False), ((3, 0), None, False, True), ((3, 0), found, True, True),
                                     ((40, 0), found, False, True)):
        d = driver_with_rules(Stretches, goal=YARD, rounds=rounds, loose=loose, hit=hit)
        assert d.take(70, HERE, HERE) is not runs, (rounds, loose, hit)
    assert driver_with_rules(Stretches, goal=YARD, rounds=(0, 0), spent_all=True, loose=found).take(70, HERE, HERE)
    for goal, rounds, leaves in ((YARD, (40, 0), True), (YARD, (3, 0), False), (PLAIN, (40, 0), False)):
        d = driver_with_rules(Stretches, goal=goal, rounds=rounds, loose=found)
        d.later_walk(0.0, 70, {}, HERE, HERE, d.goals[goal])
        assert (d.s["loose"] is None) == leaves, (goal, rounds)


@check
def stretches_no_way():
    """Allow fighting after HELD ticks without a planner reply. Resume running as soon as the reply arrives."""
    d = driver_with_rules(Stretches, goal=HALL, planner=SimpleNamespace(answers={}),
                          later_way={"way": None, "ask": 7, "asked_at": 100})
    foe = (156, (3.0, 0.0, 0.0))
    fought = [tried(d, 100 + stretches.HELD - 1, foe)[1], tried(d, 100 + stretches.HELD, foe)[1]]
    d.s["planner"].answers[7] = {}
    assert fought + [tried(d, 101 + stretches.HELD, foe)[1]] == [False, True, False], fought


@check
def stretches_blades():
    """The pair with blades before the ninth level's hall is fought by the driver's own rules, where it is near and the unit has
    something to fire."""
    got = [tried(driver_with_rules(Stretches, goal=HALL, spent_all=dry), 67, (squad, (away, 0.0, 0.0)))[1]
           for squad, away, dry in ((stretches.BLADES, 4.0, False), (stretches.BLADES, 12.0, False),
                                    (stretches.BLADES, 4.0, True), (150, 4.0, False))]
    assert got == [True, False, False, False], got


@check
def stretches_cleared():
    """At the ramp foot and goal 6082, hunt nearby enemies until the area stays quiet or time runs out.
    Move on at 6082 when the script starts sending enemies endlessly. A unit already up the ramp hunts
    before skipping its foot."""
    foe = Actor(9, 131, 3, (6.0, 0.0, 1.0), 3, 2.0)
    d, seen = driver_with_rules(Stretches, goal=HALL), []
    for tick, actors in ((1000, [foe]), (1050, []), (1000 + stretches.QUIET - 1, []), (1000 + stretches.QUIET, [])):
        d.s["actors"] = actors
        seen += walked(d, (tick, HERE, "foot9"))
    d.s["actors"] = [foe]
    seen += walked(d, (1100, HERE, 6082), (1101, HERE, 6081), (1100 + stretches.CLEAR_MOST, HERE, 6082))
    assert seen == ["hunt", "hunt", "hunt", "walk", "hunt", "walk", "walk"], seen
    # Start a fresh attempt so the time limit cannot hide the effect of reinforcements.
    endless = driver_with_rules(Stretches, goal=HALL, actors=[foe], later_threads={stretches.ENDLESS: 1})
    assert walked(endless, (1102, HERE, 6082)) == ["walk"], endless.calls
    up = (-9.0, 134.0, 20.5)
    got = walked(driver_with_rules(Boarding, Stretches, goal=HALL, actors=[]),
                 (9000, up, "foot9"), (9000 + stretches.QUIET, up, "foot9"))
    assert got == ["hunt", "stop", "passed"], got


@check
def stretches_out_of_reach():
    """An enemy the hunt gives up does not hold the unit for LEFT_FOR ticks unless it sees the unit.
    After that, it can hold the unit again."""
    for sight, left, goes_on in ((0, {9: 1000}, True), (3, {9: 1000}, False), (0, {}, False), (0, {9: -900}, False)):
        d = driver_with_rules(Stretches, goal=HALL, actors=[Actor(9, 131, 3, (6.0, 0.0, 1.0), sight, 2.0)], later_left=left)
        got = walked(d, (1001, HERE, 6082), (1001 + stretches.QUIET, HERE, 6082))
        assert got == ["hunt", "walk" if goes_on else "hunt"], (sight, left, got)


@check
def stretches_awaited():
    """At goal 9075, move back and wait for the enemies, but not for armored ones, nor where one stands. After AWAIT_MOST
    ticks, hunt until the area stays quiet for QUIET ticks or clearing reaches CLEAR_MOST ticks in all.
    A unit that starts farther than NEAR from the waiting point skips clearing.
    After a restore, it skips the shield wait more than THERE and at most AHEAD from that point."""
    x, y, z = back = stretches.AWAIT[9075]
    foe = Actor(9, 222, 3, (x + 9.0, y, z), 3, 1.0)
    d = driver_with_rules(Stretches, goal=HALL, actors=[foe])
    late, away = 20000 + stretches.AWAIT_MOST, [(x + (stretches.NEAR + 1.0) * k / 3.0, y, z) for k in (1, 2, 3)]
    got = walked(d, (20000, (x + 3.0, y, z), 9075), (20010, back, 9075), (late, back, 9075),
                 *((late + 90 * k, place, 9075) for k, place in enumerate(away)), (20000 + stretches.CLEAR_MOST, away[-1], 9075))
    assert got == [("go", back), "stop", "hunt", "hunt", "hunt", "hunt", "walk"], got
    beyond = driver_with_rules(Stretches, goal=HALL, actors=[foe])
    assert walked(beyond, (20000, away[2], 9075), (20010, away[1], 9075)) == ["walk", "walk"]
    hard = driver_with_rules(Stretches, goal=HALL, actors=[foe], armored={foe.squad})
    assert walked(hard, (20000, back, 9075), (20000 + stretches.QUIET, back, 9075)) == ["stop", "walk"], hard.calls
    other = Actor(10, 230, 3, (x + 12.0, y, z), 3, 1.0)
    for stands, did in ((foe.place, ("go", back)), ((x + 2.0, y, z), "hunt")):
        held = driver_with_rules(Stretches, goal=HALL, actors=[foe._replace(place=stands), other], armored={foe.squad})
        assert walked(held, (20000, away[1], 9075)) == [did], (stands, held.calls)      # (not back to where an armored one is)
    held.s["rush"] = 20000
    assert walked(held, (20001, away[1], 9075)) == ["walk"], "a run that stops"
    fetches = driver_with_rules(Stretches, goal=HALL, actors=[foe], bomb="a grenade")
    assert walked(fetches, (20000, (x + 3.0, y, z), 9075)) == ["walk"], "a grenade left lying"
    for ahead, stands in ((5.0, False), (0.0, True), (stretches.AHEAD - 1.0, False), (stretches.AHEAD + 1.0, True)):
        back_again = driver_with_rules(Stretches, goal=HALL, restored=1)
        back_again.goals = [9075]
        back_again.s["goal"] = 0
        assert back_again.restored(0.0, 20000, (x + ahead, y, z)) == stands and ("restored" in back_again.s) == stands, ahead


@check
def stretches_kept_to():
    """Where a level's step tells the unit to keep to a place it normally runs back from farther than BACK away,
    without a stop for its shield, a weapon or a fight. At an UNSEEN goal it can fetch a weapon first.
    At the place, and at other steps, it fights."""
    place, foe = (50.0, 0.0, 0.0), (230, (92.0, 0.0, 0.0))
    for step, runs in (("keep", True), ("stand", False)):
        d = driver_with_rules(Stretches, goal=0)
        d.later_level = lambda: {"waits": {"kept": ((step, place, ("ticks", 9000)),)}}
        d.goals = ["kept"]
        assert tried(d, 100, foe, pos=(95.0, 0.0, 0.0)) == (not runs,) * 4, (step, d.calls)
        assert tried(d, 101, foe, pos=place) == (True,) * 4, (step, d.calls)
    for goal, runs in (("kept", True), (stretches.UNSEEN[0], False)):       # fetch first only at an UNSEEN goal
        d = driver_with_rules(Stretches, loose="a weapon", spent_all=True)
        d.later_level = lambda goal=goal: {"waits": {goal: (("keep", place, ("ticks", 9000)),)}}
        d.goals = [goal]
        d.s["goal"] = 0
        assert stretches.runs(d, 100, (95.0, 0.0, 0.0)) == runs, goal
