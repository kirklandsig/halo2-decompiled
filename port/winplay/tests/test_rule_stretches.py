"""port/winplay/tests/test_rule_stretches.py: driver_rules/stretches.py: the stretches that are run, cleared, waited for or
outlasted."""

from types import SimpleNamespace

from winplay.driver_rules import stretches
from winplay.driver_rules.boarding import Boarding
from winplay.driver_rules.stretches import Stretches
from winplay.tests.rule_worlds import HALL, HERE, PLAIN, YARD, unit
from winplay.tests.support import check


def tried(d, tick, *foes, pos=HERE):
    """What the driver does at a tick with these FOES [(squad, place)] about: whether it goes back for its shield, fights, takes a
    weapon and stands after a set back."""
    d.s["actors"] = [(8 + i, squad, 3, place, 3, 1.0) for i, (squad, place) in enumerate(foes)]
    return d.shield(0.0, tick, pos, HERE), d.fight(0.0, tick, pos, HERE), d.take(tick, pos, HERE), d.restored(0.0, tick, pos)


def walked(d, *looks):
    """The driver's own that LOOKS [(tick, place, goal)] call."""
    d.calls[:] = []
    for tick, at, goal in looks:
        d.later_walk(0.0, tick, {}, at, HERE, goal)
    return list(d.calls)


@check
def stretches_run():
    """On a stretch that is run the unit passes whoever is there: no fight, no way back, no weapon fetched; and strikes at one at
    arm's length only once it gets no farther. One stretch is run only below a height. Elsewhere the driver does as it does."""
    near, at_arm = (156, (3.0, 0.0, 0.0)), (156, (1.0, 0.0, 0.0))
    d = unit(Stretches, goal=HALL, fight={"on": True}, retreat=5)
    assert tried(d, 65, near) == (False, False, False, True) and d.calls == ["end", "stand"] and "retreat" not in d.s, d.calls
    d.s["later_way"] = {"best": (1, 2.0, 66)}
    assert [tried(d, 66 + k, at_arm)[1] for k in (1, stretches.HELD)] == [False, True], "held up, and it does nothing"
    assert tried(unit(Stretches, goal=PLAIN), 70, near) == (True,) * 4
    for over, runs in ((1.0, False), (-1.0, True)):
        d = unit(Stretches, goal=YARD)
        assert tried(d, 70, near, pos=(0.0, 0.0, stretches.BELOW[10033] + over))[0] is not runs, over


@check
def stretches_arms_first():
    """A unit that has next to nothing left to fire fetches a weapon that it has found before it runs, but not under fire."""
    found = (77, (4.0, 0.0, 0.0), 100)
    for rounds, loose, hit, runs in (((3, 0), found, False, False), ((3, 0), None, False, True), ((3, 0), found, True, True),
                                     ((40, 0), found, False, True)):
        d = unit(Stretches, goal=YARD, rounds=rounds, loose=loose, hit=hit)
        assert d.take(70, HERE, HERE) is not runs, (rounds, loose, hit)
    assert unit(Stretches, goal=YARD, rounds=(0, 0), spent_all=True, loose=found).take(70, HERE, HERE)


@check
def stretches_no_way():
    """A unit whose way is still being planned after a while fights as it does elsewhere, until the way is there."""
    d = unit(Stretches, goal=HALL, planner=SimpleNamespace(answers={}), later_way={"way": None, "ask": 7, "asked_at": 100})
    foe = (156, (3.0, 0.0, 0.0))
    fought = [tried(d, 100 + stretches.HELD - 1, foe)[1], tried(d, 100 + stretches.HELD, foe)[1]]
    d.s["planner"].answers[7] = {}
    assert fought + [tried(d, 101 + stretches.HELD, foe)[1]] == [False, True, False], fought


@check
def stretches_blades():
    """The pair with blades before the ninth level's hall is fought by the driver's own rules, where it is near and the unit has
    something to fire."""
    got = [tried(unit(Stretches, goal=HALL, spent_all=dry), 67, (squad, (away, 0.0, 0.0)))[1] for squad, away, dry in (
        (stretches.BLADES, 4.0, False), (stretches.BLADES, 12.0, False), (stretches.BLADES, 4.0, True), (150, 4.0, False))]
    assert got == [True, False, False, False], got


@check
def stretches_cleared():
    """Before the ramp, and before the volume behind which they do not end, the unit goes after those near until nobody has
    been for a while, but not for ever, nor once the script that sends them without an end runs. One that went up the ramp
    after them does not come down again for its foot."""
    foe = [9, 131, 3, (6.0, 0.0, 1.0), 3, 2.0]
    d, seen = unit(Stretches, goal=HALL), []
    for tick, actors in ((1000, [foe]), (1050, []), (1050 + stretches.QUIET - 1, []), (1000 + stretches.QUIET, [])):
        d.s["actors"] = actors
        seen += walked(d, (tick, HERE, "foot9"))
    d.s["actors"] = [foe]
    seen += walked(d, (1100, HERE, 6082), (1101, HERE, 6081), (1100 + stretches.CLEAR_MOST, HERE, 6082))
    assert seen == ["hunt", "hunt", "walk", "walk", "hunt", "walk", "walk"], seen
    d.s["later_threads"] = {stretches.ENDLESS: 1}
    assert walked(d, (1102, HERE, 6082)) == ["walk"], d.calls
    up = (-9.0, 134.0, 20.5)
    got = walked(unit(Boarding, Stretches, goal=HALL, actors=[]), (9000, up, "foot9"), (9000 + stretches.QUIET, up, "foot9"))
    assert got == ["hunt", "stop", "passed"], got


@check
def stretches_awaited():
    """A group of the twelfth level is waited for a step back; those who stay away are gone after in the end, but not for ever.
    A unit that a checkpoint has set down beyond the place goes on, and not back."""
    x, y, z = back = stretches.AWAIT[9075]
    foe = [9, 222, 3, (x + 9.0, y, z), 3, 1.0]
    d = unit(Stretches, goal=HALL, actors=[foe])
    late, away = 20000 + stretches.AWAIT_MOST, [(x + (stretches.NEAR + 1.0) * k / 3.0, y, z) for k in (1, 2, 3)]
    got = walked(d, (20000, (x + 3.0, y, z), 9075), (20010, back, 9075), (late, back, 9075),
                 *((late + 90 * k, place, 9075) for k, place in enumerate(away)), (20000 + stretches.CLEAR_MOST, away[-1], 9075))
    assert got == [("go", back), "stop", "hunt", "hunt", "hunt", "hunt", "walk"], got
    beyond = unit(Stretches, goal=HALL, actors=[foe])
    assert walked(beyond, (20000, away[2], 9075), (20010, away[1], 9075)) == ["walk", "walk"]


@check
def stretches_outlasted():
    """The twelfth level's last fight, which its script ends after ten minutes: the unit goes back to its place, running and
    not standing for its shield, stands there and goes after nobody; who comes to it there is fought. In any other wait the
    driver's own hunt goes on."""
    x, y, z = place = stretches.HOLD_OUT["last12"]
    d, inside = unit(Stretches), (x + 45.0, y, z)
    d.goals = [*d.goals, "last12"]
    d.s["goal"] = len(d.goals) - 1
    assert [d.later_hunt(0.0, 100, {}, at, HERE) for at in (inside, place)] == [True, False] and d.calls == [("go", place)], d.calls
    foe = (230, (x + 48.0, y, z))
    assert tried(d, 100, foe, pos=inside) == (False,) * 4 and tried(d, 101, foe, pos=place) == (True,) * 4, d.calls
    d.s["goal"], d.calls[:] = PLAIN, []
    assert d.later_hunt(0.0, 102, {}, inside, HERE) and d.calls == ["hunt"], d.calls
