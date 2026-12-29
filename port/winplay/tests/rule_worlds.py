"""port/winplay/tests/rule_worlds.py: a stand-in for port/play's driver, for the checks of driver_rules/boarding.py and
driver_rules/stretches.py. Start with driver_with_rules() to set up a test driver."""

from types import SimpleNamespace

from winplay.driver_rules import boarding, stretches, with_rules
from winplay.tests.arms_worlds import SWARM

HERE = (0.0, 0.0, 0.0)
CAR, HALL, OTHER_CAR, PLAIN, YARD = 1, 0, 2, 3, 4       # indexes into Driver.goals
BOARDING_SQUAD_9, BOARDING_SQUAD_15 = 137, 60           # the squads in the steps of "board9" and "board15"


class Driver:
    """What the rules find of the driver, and what they call."""
    goals = [stretches.HALL, boarding.GOAL, "board15", boarding.BEFORE, 10033]

    def __init__(self):
        self.s = {"later": boarding.LEVEL, "goal": CAR, "restored": {"tick": 1}}
        self.said, self.calls, self.sent = [], [], []

    def log(self, line):
        self.said.append(line)

    def where(self, p):
        return "(%.1f %.1f)" % p[:2]

    def calm(self, tick):
        return not self.s.get("hit")

    def dry(self):
        return bool(self.s.get("spent_all"))

    def send(self, lines):
        self.sent.append(list(lines))

    def enemy(self, team):
        return team == 3

    def sees(self, a):
        return a.sight > 0

    def middle_of_actor(self, reads, a):
        return reads.get(a.record, a.place)

    def later_level(self):
        return {"waits": {boarding.GOAL: (("board", (BOARDING_SQUAD_9,), ("global", 26)),),
                          "board15": (("board", (BOARDING_SQUAD_15,), ("runs", 1)),)}}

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
    """Return a stand-in for the driver's package, as far as the rules go by it.
    Its level lists are fresh, so each test can let the rules change them."""
    goals = (6073, boarding.BEFORE, 6081, stretches.ENDS, stretches.HALL)
    later = SimpleNamespace(LEVELS={boarding.LEVEL: {"goals": goals, "waits": {}},
                                    79: {"goals": (8000,)}},
                            ALL_GOALS=())
    return SimpleNamespace(enemies=SimpleNamespace(SWARM=SWARM), levels=SimpleNamespace(later=later),
                           later_steps=SimpleNamespace(LEFT_FOR=1500))


def driver_with_rules(*rules, **state):
    """Return a driver with the given rules and override its initial state with the keyword arguments."""
    d = with_rules(Driver, parts(), rules)()
    d.s.update(state)
    return d
