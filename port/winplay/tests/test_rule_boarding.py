"""port/winplay/tests/test_rule_boarding.py: driver_rules/boarding.py: the fight won by boarding a car, and the stretches that are run."""

from winplay.driver_rules import boarding, with_rules
from winplay.driver_rules.boarding import Boarding
from winplay.tests.support import check


@check
def driven_boarding():
    """At the ninth level's last fight the unit goes for the car as long as that is low and near, past its guards and with a
    falling shield, and strikes at one at arm's length; on the car it does nothing but strike; a car it does not come upon is
    let go for a while; and at any other goal nothing changes."""

    class Own:
        """What the rule finds of the driver, and what it calls."""
        goals = [6089, boarding.GOAL, "board15", 6080, 10033]

        def __init__(self):
            self.s, self.said, self.calls, self.sent = {"later": 112, "goal": 1, "restored": {"tick": 1}}, [], [], []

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
    levels = type("Later", (), {"LEVELS": {112: {"goals": (6073, 6080, 6081, 6082, 6089), "waits": {}}, 79: {"goals": (8000,)}}})
    Unit = with_rules(Own, {"later": levels}, (Boarding,))
    assert issubclass(Unit, Boarding) and with_rules(Unit, {}, (Boarding,)) is Unit and with_rules(object, {}, (Boarding,)) is object, \
        "added to one that has no such step, or twice"
    level = levels.LEVELS[112]
    assert level["goals"] == (6073, 6080, "foot9", 6081, 6082, 6089) and level["waits"]["foot9"][0][0] == "fall", level
    assert levels.ALL_GOALS == level["goals"] + (8000,)
    here = (0.0, 0.0, 0.0)

    def tried(d, tick, car, *guards):
        """What the driver does at a tick, the car's place given and those of its guards."""
        d.s["actors"] = [(7, 137, 3, (0.0, 0.0, 50.0), 3, 1.5)] + [(8 + i, 156, 3, g, 3, 1.0) for i, g in enumerate(guards)]
        d.later_sample(0.0, tick, {7: car}, None, here, here)
        d.calls[:] = []
        got = (d.shield(0.0, tick, here, here), d.fight(0.0, tick, here, here), d.take(tick, here, here), d.restored(0.0, tick, here))
        return got, d.calls
    d = Unit()
    d.s["fight"], d.s["retreat"] = {"on": True}, 5
    got, calls = tried(d, 100, (5.0, 0.0, 1.0), (3.0, 0.0, 0.0))
    assert got == (False,) * 4 and calls == ["end"] and "retreat" not in d.s and "restored" not in d.s, (got, calls, d.s)
    assert len(d.said) == 1 and "1.50 of body and shield, 5.0 away and +1.0 high" in d.said[0], d.said
    assert tried(d, 110, (5.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0] == (False, True, False, False), "one at arm's length is let be"
    for car in ((5.0, 0.0, 3.0), (12.0, 0.0, 0.0), (5.0, 0.0, -3.0)):
        assert tried(d, 120, car, (3.0, 0.0, 0.0))[0] == (True,) * 4, "a car out of reach at %s" % (car,)
    # (no longer than GIVE_UP for one it does not come upon; and after PAUSE again)
    seen = [tried(d, 200 + k, (5.0, 0.0, 1.0))[0][1] for k in (0, boarding.GIVE_UP, boarding.GIVE_UP + 1,
                                                              boarding.GIVE_UP + boarding.PAUSE + 1)]
    assert seen == [False, False, True, False], seen
    assert tried(d, 50, (5.0, 0.0, 1.0))[0][1] is False and d.s["car_since"] == 50, "a time of before a set back kept"
    # on the car: blows, as often as BLOW, and nothing else, its shield low or not
    d.s["seat"], d.s["fight"], d.sent[:] = {"seat": 1}, {"on": True}, []
    got, calls = tried(d, 60, (0.5, 0.0, 0.5), (0.5, 0.0, 0.0))
    assert got[:2] == (False, False) and calls[0] == "end", (got, calls)
    for tick in range(60, 60 + 3 * boarding.BLOW, 2):
        d.later_board(0.0, tick, {}, here, here, (137,))
    assert len(d.sent) == 3 and all(x[-1] == "+0 press b-button 4t" for x in d.sent) and "board" not in d.calls, d.sent
    assert d.s["later_on"] == 60 and "seat 1" in d.said[-1], d.said
    # on the way to the hall: past them, wherever the car is
    d.s.update(goal=0, seat=None)
    assert tried(d, 65, (50.0, 0.0, 1.0), (3.0, 0.0, 0.0))[0] == (False, False, False, True) and \
        not tried(d, 66, (50.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0][1], "not past them before the hall"
    d.s["later_way"] = {"best": (1, 2.0, 66)}
    assert [tried(d, 66 + k, (50.0, 0.0, 1.0), (1.0, 0.0, 0.0))[0][1] for k in (1, boarding.HELD)] == [False, True], "held up, and it does nothing"
    # (but the pair with blades is fought by the driver's own rules, where it is near and the unit has something to fire)
    d.s.pop("later_way")
    got = []
    for squad, place, dry in ((149, (4.0, 0.0, 0.0), False), (149, (12.0, 0.0, 0.0), False), (149, (4.0, 0.0, 0.0), True), (150, (4.0, 0.0, 0.0), False)):
        d.s["actors"], d.s["spent_all"] = [[9, squad, 3, place, 3, 2.0]], dry
        got.append(d.fight(0.0, 67, here, here))
    assert got == [True, False, False, False], got
    # before the ramp, and before the volume behind which they do not end: after those near until nobody has been for a while
    foe, seen = [9, 131, 3, (6.0, 0.0, 1.0), 3, 2.0], []
    d.s.update(actors=[foe], spent_all=False)
    for tick, actors in ((1000, [foe]), (1050, []), (1050 + boarding.CLEAR_FOR - 1, []), (1000 + boarding.CLEAR_FOR, [])):
        d.s["actors"], d.calls[:] = actors, []
        d.later_walk(0.0, tick, {}, here, here, "foot9")
        seen += d.calls
    d.s["actors"] = [foe]
    for tick, goal in ((1100, 6082), (1101, 6081), (1100 + boarding.CLEAR_MOST, 6082)):
        d.calls[:] = []
        d.later_walk(0.0, tick, {}, here, here, goal)
        seen += d.calls
    d.s["later_threads"], d.calls[:] = {boarding.ENDLESS: 1}, []
    d.later_walk(0.0, 1102, {}, here, here, 6082)
    d.s.pop("later_threads")
    assert seen == ["hunt", "hunt", "walk", "walk", "hunt", "walk", "walk"] and d.calls == ["walk"], (seen, d.calls)
    # (and one that went up the ramp after them does not come down again for its foot)
    d.s["actors"], d.calls[:] = [], []
    for tick in (9000, 9000 + boarding.CLEAR_FOR):
        d.later_walk(0.0, tick, {}, (-9.0, 134.0, 20.5), here, "foot9")
    assert d.calls == ["hunt", "stop", "passed"], d.calls
    # a group of the twelfth level is waited for a step back and not gone after, and not for ever
    back = boarding.AWAIT[9075]
    beside = (back[0] + 3.0, back[1], back[2])
    d.s["actors"], d.calls[:] = [[9, 222, 3, (back[0] + 9.0, back[1], back[2]), 3, 1.0]], []
    far = (back[0] + boarding.CLEAR_NEAR + 1.0, back[1], back[2])       # (set down beyond it by a checkpoint: on, and not back)
    for tick, at in ((20000, beside), (20010, back), (20020, far), (20000 + boarding.AWAIT_MOST, back)):
        d.later_walk(0.0, tick, {}, at, here, 9075)
    assert d.calls == [("go", back), "stop", "walk", "walk"], d.calls
    # one stretch is run only below a height: above it the unit fights as anywhere
    d.s.update(goal=4, seat=None)
    d.s.pop("later_way", None)
    d.s["actors"] = [(8, 63, 3, (3.0, 0.0, 0.0), 3, 1.0)]
    runs = [d.shield(0.0, 70, (0.0, 0.0, z), here) for z in (boarding.BELOW[10033] + 1.0, boarding.BELOW[10033] - 1.0)]
    assert runs == [True, False], runs
    # another level's boarding, and any other goal: as it was
    for goal, seat in ((2, {"seat": 1}), (2, None), (3, None)):
        d.s.update(goal=goal, seat=seat)
        assert tried(d, 70, (5.0, 0.0, 1.0), (3.0, 0.0, 0.0))[0] == (True,) * 4, goal
        d.later_board(0.0, 70, {}, here, here, (60,))
        assert d.calls[-1] == "board" and len(d.sent) == 3
    return "the car first, then blows alone every %d ticks" % boarding.BLOW
