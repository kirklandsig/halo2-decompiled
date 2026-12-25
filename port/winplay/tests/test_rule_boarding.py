"""port/winplay/tests/test_rule_boarding.py: driver_rules/boarding.py: the fight won by boarding a car, and the stretches that are run."""

from types import SimpleNamespace

from winplay.driver_rules import boarding, with_rules
from winplay.driver_rules.boarding import Boarding
from winplay.tests.support import check

HERE = (0.0, 0.0, 0.0)
CAR, HALL, OTHER_CAR, PLAIN, YARD = 1, 0, 2, 3, 4       # the goals of the stand-in below, by their numbers


class Driver:
    """What the rule finds of the driver, and what it calls."""
    goals = [6089, boarding.GOAL, "board15", 6080, 10033]

    def __init__(self):
        self.s, self.said, self.calls, self.sent = {"later": 112, "goal": CAR, "restored": {"tick": 1}}, [], [], []

    def log(self, line):
        self.said.append(line)

    def where(self, p):
        return "(%.1f %.1f)" % p[:2]

    def dry(self):
        return bool(self.s.get("spent_all"))

    def send(self, lines):
        self.sent.append(list(lines))

    def enemy(self, team):
        return team == 3

    def middle_of_actor(self, reads, a):
        return reads.get(a[0], a[3])

    def later_level(self):
        return {"waits": {boarding.GOAL: (("board", (137,), ("global", 26)),), "board15": (("board", (60,), ("runs", 1)),)}}

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        self.calls.append("sample")

    def later_board(self, seconds, tick, reads, pos, fw, squads):
        self.calls.append("board")

    def fight(self, seconds, tick, pos, fw, stand=False):
        self.calls.append("fight")
        return True

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        self.calls.append("walk")

    def later_go(self, seconds, tick, reads, pos, fw, key, to):
        self.calls.append(("go", to["point"]))

    def later_hunt(self, seconds, tick, reads, pos, fw, reach=60.0):
        self.calls.append("hunt")
        return True

    def later_stop(self):
        self.calls.append("stop")

    def passed(self, seconds, tick, pos, why):
        self.calls.append("passed")

    def fight_end(self, tick, why):
        self.s["fight"]["on"] = False
        self.calls.append("end")

    def shield(self, seconds, tick, pos, fw):
        self.calls.append("back")
        return True

    def restored(self, seconds, tick, pos):
        self.calls.append("stand")
        return True

    def take(self, tick, pos, fw):
        self.calls.append("take")
        return True


def parts():
    """The driver's modules, as far as the rule goes by them: its lists of the later levels."""
    later = SimpleNamespace(LEVELS={112: {"goals": (6073, 6080, 6081, 6082, 6089), "waits": {}}, 79: {"goals": (8000,)}}, ALL_GOALS=())
    return SimpleNamespace(levels=SimpleNamespace(later=later))


def unit(**state):
    """A driver with the rule, STATE in what it knows."""
    d = with_rules(Driver, parts(), (Boarding,))()
    d.s.update(state)
    return d


def tried(d, tick, car, *guards):
    """What the driver does at a tick, the car's place given and those of its guards: whether it goes back for its shield,
    fights, takes a weapon and stands after a set back; and the driver's own that were called."""
    d.s["actors"] = [(7, 137, 3, (0.0, 0.0, 50.0), 3, 1.5)] + [(8 + i, 156, 3, g, 3, 1.0) for i, g in enumerate(guards)]
    d.later_sample(0.0, tick, {7: car}, None, HERE, HERE)
    d.calls[:] = []
    return (d.shield(0.0, tick, HERE, HERE), d.fight(0.0, tick, HERE, HERE), d.take(tick, HERE, HERE),
            d.restored(0.0, tick, HERE)), d.calls


def walked(d, *looks):
    """The driver's own that LOOKS [(tick, place, goal)] call."""
    d.calls[:] = []
    for tick, at, goal in looks:
        d.later_walk(0.0, tick, {}, at, HERE, goal)
    return list(d.calls)


@check
def boarding_join():
    """The rule fits a driver that has the ninth level's step, once, and puts the goal at the ramp's foot into its list."""
    lists = parts()
    kind = with_rules(Driver, lists, (Boarding,))
    assert issubclass(kind, Boarding) and with_rules(kind, lists, (Boarding,)) is kind and \
        with_rules(object, lists, (Boarding,)) is object, "added to one that has no such step, or twice"
    later = lists.levels.later
    level = later.LEVELS[112]
    assert level["goals"] == (6073, 6080, "foot9", 6081, 6082, 6089) and level["waits"]["foot9"][0][0] == "fall", level
    assert later.ALL_GOALS == level["goals"] + (8000,)


@check
def boarding_car_first():
    """At the ninth level's last fight the unit goes for the car as long as that is low and near, past its guards and with a
    falling shield, and strikes at one at arm's length; a car it does not come upon is let go for a while."""
    d = unit(fight={"on": True}, retreat=5)
    got, calls = tried(d, 100, (5.0, 0.0, 1.0), (3.0, 0.0, 0.0))
    assert got == (False,) * 4 and calls == ["end"] and "retreat" not in d.s and "restored" not in d.s, (got, calls, d.s)
    assert len(d.said) == 1 and "1.50 of body and shield, 5.0 away and +1.0 high" in d.said[0], d.said
    assert tried(d, 110, (5.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0] == (False, True, False, False), "one at arm's length is let be"
    for car in ((5.0, 0.0, 3.0), (12.0, 0.0, 0.0), (5.0, 0.0, -3.0)):
        assert tried(d, 120, car, (3.0, 0.0, 0.0))[0] == (True,) * 4, "a car out of reach at %s" % (car,)
    seen = [tried(d, 200 + k, (5.0, 0.0, 1.0))[0][1] for k in (0, boarding.GIVE_UP, boarding.GIVE_UP + 1,
                                                              boarding.GIVE_UP + boarding.PAUSE + 1)]
    assert seen == [False, False, True, False], seen
    assert tried(d, 50, (5.0, 0.0, 1.0))[0][1] is False and d.s["car_since"] == 50, "a time of before a set back kept"


@check
def boarding_blows():
    """On the car the unit does nothing but strike, its shield low or not."""
    d = unit(seat={"seat": 1}, fight={"on": True})
    got, calls = tried(d, 60, (0.5, 0.0, 0.5), (0.5, 0.0, 0.0))
    assert got[:2] == (False, False) and calls[0] == "end", (got, calls)
    d.sent[:] = []
    for tick in range(60, 60 + 3 * boarding.BLOW, 2):
        d.later_board(0.0, tick, {}, HERE, HERE, (137,))
    assert len(d.sent) == 3 and all(x[-1] == "+0 press b-button 4t" for x in d.sent) and "board" not in d.calls, d.sent
    assert d.s["later_on"] == 60 and "seat 1" in d.said[-1], d.said
    return "a blow every %d ticks" % boarding.BLOW


@check
def boarding_other_goals():
    """Another level's boarding, and any other goal, are the driver's own."""
    for goal, seat in ((OTHER_CAR, {"seat": 1}), (OTHER_CAR, None), (PLAIN, None)):
        d = unit(goal=goal, seat=seat)
        assert tried(d, 70, (5.0, 0.0, 1.0), (3.0, 0.0, 0.0))[0] == (True,) * 4, goal
        d.later_board(0.0, 70, {}, HERE, HERE, (60,))
        assert d.calls[-1] == "board" and not d.sent


@check
def boarding_run():
    """On the way to the hall the unit runs past the guards, wherever the car is, and strikes only once it is held up. The pair
    with blades is fought by the driver's own rules, where it is near and the unit has something to fire. One stretch is run
    only below a height."""
    d = unit(goal=HALL)
    assert tried(d, 65, (50.0, 0.0, 1.0), (3.0, 0.0, 0.0))[0] == (False, False, False, True) and \
        not tried(d, 66, (50.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0][1], "not past them before the hall"
    d.s["later_way"] = {"best": (1, 2.0, 66)}
    assert [tried(d, 66 + k, (50.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0][1] for k in (1, boarding.HELD)] == [False, True], "held up, and it does nothing"
    got = []
    for squad, place, dry in ((149, (4.0, 0.0, 0.0), False), (149, (12.0, 0.0, 0.0), False), (149, (4.0, 0.0, 0.0), True),
                              (150, (4.0, 0.0, 0.0), False)):
        got.append(unit(goal=HALL, actors=[[9, squad, 3, place, 3, 2.0]], spent_all=dry).fight(0.0, 67, HERE, HERE))
    assert got == [True, False, False, False], got
    d = unit(goal=YARD, actors=[(8, 63, 3, (3.0, 0.0, 0.0), 3, 1.0)])
    runs = [d.shield(0.0, 70, (0.0, 0.0, boarding.BELOW[10033] + z), HERE) for z in (1.0, -1.0)]
    assert runs == [True, False], runs


@check
def boarding_clears():
    """Before the ramp, and before the volume behind which they do not end, the unit goes after those near until nobody has
    been for a while, but not for ever, nor once the script that sends them without an end runs. One that went up the ramp
    after them does not come down again for its foot."""
    foe = [9, 131, 3, (6.0, 0.0, 1.0), 3, 2.0]
    d, seen = unit(goal=HALL), []
    for tick, actors in ((1000, [foe]), (1050, []), (1050 + boarding.CLEAR_FOR - 1, []), (1000 + boarding.CLEAR_FOR, [])):
        d.s["actors"] = actors
        seen += walked(d, (tick, HERE, "foot9"))
    d.s["actors"] = [foe]
    seen += walked(d, (1100, HERE, 6082), (1101, HERE, 6081), (1100 + boarding.CLEAR_MOST, HERE, 6082))
    assert seen == ["hunt", "hunt", "walk", "walk", "hunt", "walk", "walk"], seen
    d.s["later_threads"] = {boarding.ENDLESS: 1}
    assert walked(d, (1102, HERE, 6082)) == ["walk"], d.calls
    up = (-9.0, 134.0, 20.5)
    got = walked(unit(goal=HALL, actors=[]), (9000, up, "foot9"), (9000 + boarding.CLEAR_FOR, up, "foot9"))
    assert got == ["hunt", "stop", "passed"], got


@check
def boarding_awaits():
    """A group of the twelfth level is waited for a step back and not gone after, and not for ever; a unit that a checkpoint
    has set down beyond it goes on, and not back."""
    x, y, z = back = boarding.AWAIT[9075]
    d = unit(goal=HALL, actors=[[9, 222, 3, (x + 9.0, y, z), 3, 1.0]])
    got = walked(d, (20000, (x + 3.0, y, z), 9075), (20010, back, 9075), (20020, (x + boarding.CLEAR_NEAR + 1.0, y, z), 9075),
                 (20000 + boarding.AWAIT_MOST, back, 9075))
    assert got == [("go", back), "stop", "walk", "walk"], got
