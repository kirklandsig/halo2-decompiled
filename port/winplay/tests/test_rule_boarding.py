"""port/winplay/tests/test_rule_boarding.py: driver_rules/boarding.py: the fight won by boarding a car."""

from winplay.driver_rules import boarding, with_rules
from winplay.driver_rules.boarding import Boarding
from winplay.tests.arms_worlds import Actor
from winplay.tests.rule_worlds import (
    BOARDING_SQUAD_9, BOARDING_SQUAD_15, HERE, OTHER_CAR, PLAIN, Driver, driver_with_rules, parts)
from winplay.tests.support import check


def decisions(driver, tick, pos):
    """Ask in order whether to retreat, fight, take a weapon and wait after a checkpoint restore."""
    return (driver.shield(0.0, tick, pos, HERE), driver.fight(0.0, tick, pos, HERE),
            driver.take(tick, pos, HERE), driver.restored(0.0, tick, pos))


def tried(d, tick, car, *guards):
    """What the driver does at a tick, the car's place given and those of its guards: whether it goes back for its shield,
    fights, takes a weapon and stands after a set back; and the driver's own calls, cleared on the next try."""
    d.s["actors"] = [Actor(7, BOARDING_SQUAD_9, 3, (0.0, 0.0, 50.0), 3, 1.5)]
    d.s["actors"] += [Actor(8 + i, 156, 3, g, 3, 1.0) for i, g in enumerate(guards)]
    d.later_sample(0.0, tick, {7: car}, None, HERE, HERE)
    d.calls[:] = []
    return decisions(d, tick, HERE), d.calls


@check
def boarding_join():
    """The rule fits a driver that has the ninth level's step, once, and puts the goal at the ramp's foot into its list."""
    lists = parts()
    kind = with_rules(Driver, lists, (Boarding,))
    assert issubclass(kind, Boarding) and with_rules(kind, lists, (Boarding,)) is kind and \
        with_rules(object, lists, (Boarding,)) is object, "added to one that has no such step, or twice"
    later = lists.levels.later
    level = later.LEVELS[boarding.LEVEL]
    assert level["goals"] == (6073, 6080, "foot9", 6081, 6082, 6089) and level["waits"]["foot9"][0][0] == "fall", level
    assert later.ALL_GOALS == level["goals"] + (8000,)


@check
def boarding_car_first():
    """At the ninth level's last fight the unit goes for the car as long as that is low and near, past its guards and with a
    falling shield, and strikes at one at arm's length; a car it does not come upon is let go for a while."""
    d = driver_with_rules(Boarding, fight={"on": True}, retreat=5)
    got, calls = tried(d, 100, (5.0, 0.0, 1.0), (3.0, 0.0, 0.0))
    assert got == (False,) * 4 and calls == ["end"] and "retreat" not in d.s and "restored" not in d.s, (got, calls, d.s)
    assert len(d.said) == 1 and "1.50 of body and shield, 5.0 away and +1.0 high" in d.said[0], d.said
    assert tried(d, 110, (5.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0] == (False, True, False, False), "one at arm's length is left alone"
    for car in ((5.0, 0.0, 3.0), (12.0, 0.0, 0.0), (5.0, 0.0, -3.0)):
        assert tried(d, 120, car, (3.0, 0.0, 0.0))[0] == (True,) * 4, "a car out of reach at %s" % (car,)
    seen = [tried(d, 200 + k, (5.0, 0.0, 1.0))[0][1] for k in (0, boarding.TRY_TICKS, boarding.TRY_TICKS + 1,
                                                              boarding.TRY_TICKS + boarding.TRY_PAUSE + 1)]
    assert seen == [False, False, True, False], seen
    assert tried(d, 50, (5.0, 0.0, 1.0))[0][1] is False and d.s["car_since"] == 50, "a time of before a set back kept"


@check
def boarding_blows():
    """On the car the unit skips retreats and ordinary fights and strikes repeatedly, its shield low or not."""
    d = driver_with_rules(Boarding, seat={"seat": 1}, fight={"on": True})
    got, calls = tried(d, 60, (0.5, 0.0, 0.5), (0.5, 0.0, 0.0))
    assert got[:2] == (False, False) and calls[0] == "end", (got, calls)
    d.sent[:] = []
    for tick in range(60, 60 + 3 * boarding.BLOW_EVERY, 2):
        d.later_board(0.0, tick, {}, HERE, HERE, (BOARDING_SQUAD_9,))
    assert len(d.sent) == 3 and all(x[-1] == "+0 press b-button 4t" for x in d.sent) and "board" not in d.calls, d.sent
    assert d.s["on_car_since"] == 60 and "seat 1" in d.said[-1], d.said
    return "a blow every %d ticks" % boarding.BLOW_EVERY


@check
def boarding_other_goals():
    """Another level's boarding and the ordinary volume goal tested here are the driver's own."""
    for goal, seat in ((OTHER_CAR, {"seat": 1}), (OTHER_CAR, None), (PLAIN, None)):
        d = driver_with_rules(Boarding, goal=goal, seat=seat)
        got, calls = tried(d, 70, (5.0, 0.0, 1.0), (3.0, 0.0, 0.0))
        assert got == (True,) * 4 and calls == ["back", "fight", "take", "stand"], (goal, got, calls)
        d.later_board(0.0, 70, {}, HERE, HERE, (BOARDING_SQUAD_15,))
        assert d.calls[-1] == "board" and not d.sent
