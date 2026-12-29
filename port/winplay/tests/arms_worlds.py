"""port/winplay/tests/arms_worlds.py: stand-ins for the checks of driver_rules/arms.py and driver_rules/armoured.py.

Driver stands in for port/play's driver. Field has loose objects and weapon definitions as the game's memory has them, and
its unit() makes a driver with both rules. Fight puts such a unit beside an armored enemy and a soft one.
The file also loads port/play's own driver and passes on its Actor, SWARM, Vitality and Nearest, which the checks of the
other rules use."""

import os
import struct
import sys
from types import SimpleNamespace

from winplay.driver_rules import arms, with_rules
from winplay.driver_rules.armoured import Armoured
from winplay.driver_rules.arms import Arms
from winplay.paths import PLAY, load_script

HERE = (0.0, 0.0, 0.0)
# The numbers of the weapons' definitions: one fed by a magazine, one by a charge, one that fires once a pull, one whose
# definition cannot be read, and a blade
MAGAZINE, CHARGE, ONCE, UNREAD, BLADE = 7, 8, 10, 12, 33

load_script("arms_worlds_driver", os.path.join(PLAY, "drive.py"))
objects, watches = sys.modules["driver"].objects, sys.modules["driver"].watches       # (port/play's own readers of the game's list)
enemies = sys.modules["driver"].enemies
Actor, SWARM, Vitality = enemies.Actor, enemies.SWARM, watches.Vitality
Nearest = sys.modules["driver"].planned_walk.Nearest


class Driver(objects.Objects):
    """What the rule finds of the driver, and what it calls."""
    o = {"step_away": 2.2, "melee": 1.5, "fight_range": 9.0, "fight_near": 4.0}
    goals, field, car_line = (), None, None

    def __init__(self):
        self.s, self.said, self.calls = {"later": 112, "play": 0.0, "rounds": (0, 0), "weapons_lying": [((1.0, 1.0, 0.0), 5)]}, [], []

    def memory(self, at, size):
        return self.field.memory(at, size)

    def log(self, line):
        self.said.append(line)

    def where(self, p):
        return "(%.1f %.1f)" % p[:2]

    def send(self, lines):
        self.calls.extend(lines)

    def middle_of_actor(self, reads, a):
        return a.place

    def enemy(self, team):
        return team not in (1, 9)

    def dry(self):
        return self.s["rounds"] == (0, 0) and not self.s.get("fresh")

    def rounds_now(self, reads, blade=None):
        return [(reads.get("c%d" % i), reads.get("s%d" % i)) for i in range(4)]

    def trigger(self, f, tick, fire):
        return "own"

    def calm(self, tick):
        return not self.s.get("hit")

    def middle_line(self):
        """The line that the middle of a car goes along, as (0 for x or 1 for y, its value), or None where none is known."""
        return self.car_line

    def alone(self, pos):
        return not self.s.get("near")

    def later_sample(self, seconds, tick, reads, scripts, pos, fw):
        self.calls.append("sample")

    def later_level(self):
        return {"waits": {"there": (("wait", ("ticks", 9)), ("hold", ("ticks", 9))), "car": (("board", (137,)),)}}

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        self.calls.append("walk")

    def push(self, pos, fw, to, n, tick, why):
        self.calls.append(("push", to[0]))

    def later_go(self, seconds, tick, reads, pos, fw, key, to):
        self.calls.append((key, to["point"][0]))

    def shield(self, seconds, tick, pos, fw):
        self.calls.append("back")
        return True

    def restored(self, seconds, tick, pos):
        return False

    def run_for(self, seconds, tick, pos, why, most=None):
        self.calls.append("run")

    def later_safe(self, pos, to, reach):
        return to[0] != 2.5                     # (a hole before the one at 2.5)

    def throw(self, f, tick, pos, d, a):
        return "own"

    def take(self, tick, pos, fw):
        self.s["took"] = self.s.get("take")     # (what the rule has begun before it)
        self.s["take"] = {"t0": tick, "place": self.s["weapons_lying"].pop()[0]} if self.s["weapons_lying"] else getattr(self, "take_own", None)
        return bool(self.s["take"])

    def fight(self, seconds, tick, pos, fw, stand=False):
        self.calls.append("fight")
        self.fought = self.o
        return True


class Field:
    """What lies about, as the game's memory has it: a list of objects, their records, and the weapons' definitions; and the
    driver's modules, as far as the rule goes by them."""
    POOL, TABLE = 0x10000, 0x80000
    OBJECT_SIZE = 0x240         # includes the two round counts at arms.ROUNDS_AT

    def __init__(self):
        self.heads, self.records = {}, {}
        self.parts = SimpleNamespace(
            levels=SimpleNamespace(ARMOURED={}), set_backs=sys.modules["driver"].set_backs, weapons=sys.modules["driver"].weapons,
            watches=SimpleNamespace(
                DEFINITIONS=watches.DEFINITIONS, magazine_specs=lambda i: ["kind%d" % i], weapon_specs=lambda i: ("h%d" % i, "c%d" % i, "s%d" % i)))
        self.reads = {watches.POOL: self.POOL, watches.DEFINITIONS: self.TABLE}
        self.define(MAGAZINE, 30)
        self.define(CHARGE)
        self.define(ONCE, 18, 4, barrel=1, recovers=0.35)       # (4: a behavior of objects.ONE_SHOT, one shot a pull)
        self.define(BLADE, triggers=0)

    def define(self, kind, magazine_capacity=0, trigger_behavior=0, triggers=1, barrel=0, recovers=0.05):
        """Store a weapon definition and the magazine, trigger and barrel records it points to."""
        at = 0x90000 + 0x1000 * kind
        magazine, trigger, barrels = at + 0x900, at + 0xa00, at + 0xb00
        self.records.update({
            self.TABLE + 16 * kind + 8: struct.pack("<I", at),
            magazine + objects.LOADED: struct.pack("<h", magazine_capacity),
            trigger + objects.BEHAVIOR: struct.pack("<2h", trigger_behavior, barrel),
            barrels + objects.BARREL_SIZE * barrel + objects.RECOVERY: struct.pack("<f", recovers),
            at + objects.PARTS: struct.pack("<iIiIiI", 1 if magazine_capacity else 0, magazine,
                                           triggers, trigger, 2 * triggers, barrels)})

    def lay(self, i, place, rounds=(0, 0), spent=0.0, kind=MAGAZINE, sort=arms.WEAPON_KIND, parent=0xffffffff, flags=1):
        """Build the object record at PLACE and its entry in slot I of the object list.
        SORT is the object's type in that list, such as arms.WEAPON_KIND. KIND is the number of its weapon definition.
        ROUNDS are its two round counts, and SPENT is the share of its charge that is gone.
        The parent can identify a carrier. A flags value of zero marks the object as inactive."""
        raw = bytearray(self.OBJECT_SIZE)
        struct.pack_into("<I", raw, 0, kind)
        struct.pack_into("<I", raw, arms.PARENT_AT, parent)
        struct.pack_into("<3f", raw, arms.PLACE_AT, *place)
        struct.pack_into("<f", raw, objects.CHARGE_SPENT, spent)
        struct.pack_into("<2h", raw, arms.ROUNDS_AT, *rounds)
        at = 0x20000 + 0x1000 * i
        self.records[at], self.heads[i] = bytes(raw), (0x100 + i, flags, sort, 0, at)

    def lay_ten(self):
        """Ten things, of which only those at 3.0 and at 6.0 are worth the way."""
        self.lay(3, (1.0, 0.0, 0.0))                                # (empty, by a definition whose weapons have magazines)
        self.lay(4, (1.5, 0.0, 0.0), (0, 30), parent=0x1230005)     # (somebody carries it)
        self.lay(5, (1.2, 0.0, 0.0), (0, 30), sort=0)               # (no weapon)
        self.lay(6, (1.2, 0.0, 0.0), (0, 30), flags=0)              # (an inactive object)
        self.lay(7, (1.0, 0.0, 3.0), (60, 30))                      # (a floor above)
        self.lay(8, (6.0, 0.0, 0.1), (60, 30))
        self.lay(9, (3.0, 0.0, 0.1), spent=0.4, kind=CHARGE)        # (sixty hundredths of a charge)
        self.lay(10, (2.0, 0.0, 0.0), (0, 5))                       # (not worth the way)
        self.lay(14, (0.6, 0.0, 0.0), (0, 30), kind=UNREAD)
        self.lay(13, (0.4, 0.0, 0.0), (0, 80), kind=BLADE)

    def lay_behind_hole(self):
        self.lay(11, (2.5, 0.0, 0.0), kind=CHARGE)

    def memory(self, at, size):
        if at == self.POOL:
            return b"".join(struct.pack("<HBBII", *self.heads.get(i, (0, 0, 0, 0, 0))) for i in range(watches.POOL_SIZE))[:size]
        return self.records[at][:size] if at in self.records else None

    def unit(self, fight_method=None, **state):
        """Build a driver with both rules, optionally replacing the fight method they call."""
        if fight_method is None:
            driver = type("Driver", (Driver,), {"field": self})
        else:
            driver = type("Striker", (Driver,), {"field": self, "fight": fight_method})
        d = with_rules(driver, self.parts, (Arms, Armoured))()
        d.s.update(state)
        return d


class Fight:
    """A unit at the goal "there" beside an armoured enemy (squad 62) and a soft one (squad 68), and what each of its fights
    was given: whom it was shown, how far it steps back, the driver's table, and how far it fires."""

    def __init__(self):
        field = Field()
        self.foe, self.soft = Actor(5, 62, 3, (1.0, 0.0, 0.0), 3, 0.8), Actor(6, 68, 7, (2.0, 0.0, 0.0), 3, 0.9)
        self.seen, self.away, self.listed, self.reach, self.table = [], [], [], [], field.parts.levels.ARMOURED
        self.around = []
        self.unit = field.unit(fight_method=self.blow, goal=1, later_step={}, fight={"blows": 0, "target": 5},
                               actors=[self.foe, self.soft])
        self.unit.goals = ("here", "there", 9001)

    def blow(self, seconds, tick, pos, fw, *more):
        d = self.unit
        self.seen.append([a.record for a in d.s["actors"]])
        self.away.append(d.o["step_away"])
        self.listed.append(self.table.get("there"))
        self.reach.append(d.o["fight_range"])
        d.s["fight"]["blows"] += 1
        d.s["fight"]["target"] = self.seen[-1][0] if self.seen[-1] else None
        if d.s["fight"]["target"] == 6:
            self.change("soft", left=self.soft.left - 0.1)
        return bool(self.seen[-1])

    def change(self, who, **new):
        """Replaces an enemy with a copy that has the supplied changes.
        Update both the original actor list and the list the rule shows to the fight."""
        was = getattr(self, who)
        now = was._replace(**new)
        setattr(self, who, now)
        for actors in (self.around, self.unit.s["actors"]):
            actors[:] = [now if a is was else a for a in actors]

    def go(self, *ticks):
        got = []
        for tick in ticks:
            self.around = self.unit.s["actors"]      # (the rule shows a fight a list of its own)
            got.append(self.unit.fight(0.0, tick, HERE, HERE))
        return got
