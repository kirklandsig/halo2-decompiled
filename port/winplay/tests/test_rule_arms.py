"""port/winplay/tests/test_rule_arms.py: driver_rules/arms.py: the weapons that lie about, and an armoured enemy."""

import struct
from types import SimpleNamespace

from winplay.driver_rules import arms, with_rules
from winplay.driver_rules.arms import Arms
from winplay.tests.support import check

HERE = (0.0, 0.0, 0.0)
MAGAZINE, CHARGE, ONCE, UNREAD, BLADE = 7, 8, 10, 12, 33        # the numbers of the weapons' definitions


class Driver:
    """What the rule finds of the driver, and what it calls."""
    o = {"step_away": 2.2, "melee": 1.5, "fight_range": 9.0, "fight_near": 4.0}
    goals, field = (), None

    def __init__(self):
        self.s, self.said, self.calls = {"later": 112, "play": 0.0, "rounds": (0, 0), "fallen": [((1.0, 1.0, 0.0), 5)]}, [], []

    def memory(self, at, size):
        return self.field.memory(at, size)

    def log(self, line):
        self.said.append(line)

    def where(self, p):
        return "(%.1f %.1f)" % p[:2]

    def send(self, lines):
        self.calls.extend(lines)

    def middle_of_actor(self, reads, a):
        return a[3]

    def enemy(self, team):
        return team not in (1, 9)

    def dry(self):
        return self.s["rounds"] == (0, 0) and not self.s.get("fresh")

    def rounds_now(self, reads, blade=None):
        return [(reads.get("c%d" % i), reads.get("s%d" % i)) for i in range(4)]

    def actors(self, seconds, tick, reads, pos, fw):
        self.calls.append("actors")

    def single(self):
        return "own"

    def pull_ticks(self):
        return 12, 5

    def trigger(self, f, tick, fire):
        return self.pull_ticks()

    def calm(self, tick):
        return not self.s.get("hit")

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
        return self.o.get("restore_stand", 300)

    def run_for(self, seconds, tick, pos, why, most=None):
        self.calls.append("run")

    def later_safe(self, pos, to, reach):
        return to[0] != 2.5                     # (a hole before the one at 2.5)

    def throw(self, f, tick, pos, d, a):
        return "own"

    def take(self, tick, pos, fw):
        self.s["took"] = self.s.get("take")     # (what the rule has begun before it)
        self.s["take"] = {"t0": tick, "place": self.s["fallen"].pop()[0]} if self.s["fallen"] else getattr(self, "take_own", None)
        return bool(self.s["take"])

    def fight(self, seconds, tick, pos, fw, stand=False):
        self.calls.append("fight")
        self.fought = self.o
        return True


class Field:
    """What lies about, as the game's memory has it: a list of objects, their records, and the weapons' definitions; and the
    driver's modules, as far as the rule goes by them."""
    POOL, TABLE = 0x10000, 0x80000

    def __init__(self):
        self.heads, self.records = {}, {}
        self.parts = SimpleNamespace(
            levels=SimpleNamespace(ARMOURED={}), watches=SimpleNamespace(
                HELD="held", POOL="pool", VOLUMES="volumes", magazine_specs=lambda i: ["kind%d" % i],
                charged=lambda reads, i: reads.get("charged%d" % i), weapon_specs=lambda i: ("h%d" % i, "c%d" % i, "s%d" % i)))
        self.reads = {"pool": self.POOL, arms.TABLE: self.TABLE, "volumes": 112}
        self.define(MAGAZINE, 30)
        self.define(CHARGE)
        self.define(ONCE, 18, 4, barrel=1, recovers=0.35)
        self.define(BLADE, triggers=0)

    def define(self, kind, most=0, does=0, triggers=1, barrel=0, recovers=0.05):
        """A weapon's definition: the MOST rounds of its magazine, what a pull of the trigger does, and its barrel's pause."""
        at = 0x90000 + 0x1000 * kind
        self.records.update({
            self.TABLE + 16 * kind + 8: struct.pack("<I", at), at + 0x900 + arms.MOST: struct.pack("<h", most),
            at + 0xa00 + arms.TRIGGER: struct.pack("<2h", does, barrel),
            at + 0xb00 + arms.BARREL * barrel + arms.RECOVERS: struct.pack("<f", recovers),
            at + arms.LISTS: struct.pack("<iIiIiI", 1 if most else 0, at + 0x900, triggers, at + 0xa00, 2 * triggers, at + 0xb00)})

    def lay(self, i, place, rounds=(0, 0), spent=0.0, kind=MAGAZINE, sort=arms.WEAPON, parent=0xffffffff, flags=1):
        """Object I of the list put down at PLACE."""
        raw = bytearray(0x240)
        struct.pack_into("<I", raw, 0, kind)
        struct.pack_into("<I", raw, arms.PARENT, parent)
        struct.pack_into("<3f", raw, arms.PLACE, *place)
        struct.pack_into("<f", raw, arms.CHARGE_SPENT, spent)
        struct.pack_into("<2h", raw, arms.COUNTS, *rounds)
        at = 0x20000 + 0x1000 * i
        self.records[at], self.heads[i] = bytes(raw), (0x100 + i, flags, sort, 0, at)

    def lay_ten(self):
        """Ten things, of which only those at 3.0 and at 6.0 are worth the way."""
        self.lay(3, (1.0, 0.0, 0.0))                                # (empty, by a definition whose weapons have magazines)
        self.lay(4, (1.5, 0.0, 0.0), (0, 30), parent=0x1230005)     # (somebody carries it)
        self.lay(5, (1.2, 0.0, 0.0), (0, 30), sort=0)               # (no weapon)
        self.lay(6, (1.2, 0.0, 0.0), (0, 30), flags=0)              # (a free place of the list)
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
            return b"".join(struct.pack("<HBBII", *self.heads.get(i, (0, 0, 0, 0, 0))) for i in range(arms.LIST_MOST))[:size]
        return self.records[at][:size] if at in self.records else None

    def unit(self, **state):
        """A driver with the rule, STATE in what it knows."""
        d = with_rules(type("Driver", (Driver,), {"field": self}), self.parts, (Arms,))()
        d.s.update(state)
        return d


@check
def arms_join():
    """The rule fits a driver that has what it goes by, once."""
    field = Field()
    unit = type(field.unit())
    assert with_rules(Driver, SimpleNamespace(), (Arms,)) is Driver and issubclass(unit, Arms) and \
        with_rules(unit, field.parts, (Arms,)) is unit, "added without the driver's list, or twice"


@check
def arms_dry():
    """A unit is dry by what is read of its weapons, also with one just picked up; before the later levels the driver's own
    answer holds."""
    d = Field().unit(fresh=5)
    for later, have, spent in ((112, (0, 0), True), (112, (0, None), True), (112, (0, 9), False), (None, (0, 0), False)):
        d.s.update({"later": later, "rounds": have})
        assert d.dry() is spent, (later, have)


@check
def arms_loose():
    """With its weapons all but dry the driver is given the nearest weapon worth the way that nobody carries, by the game's
    own list, in place of the falls it remembers; a fight fought with nothing waits for one close by; one gone to is not
    gone to again at once; and with plenty of rounds left, or on an earlier level, nothing changes."""
    field = Field()
    field.lay_ten()
    d, reads = field.unit(), field.reads
    d.later_sample(0.0, 100, reads, None, HERE, HERE)
    assert d.s["fallen"] == [((3.0, 0.0, struct.unpack("<f", struct.pack("<f", 0.1))[0]), 100)] and d.calls == ["sample"], d.s
    assert len(d.said) == 1 and "5 weapons lie about: one with 60" in d.said[0], d.said
    assert not d.fight(0.0, 101, HERE, HERE) and d.calls == ["sample"], "it fought with nothing, a weapon 3.0 away"
    assert d.take(102, HERE, HERE) and not d.fight(0.0, 103, HERE, HERE), d.s
    assert d.fight(0.0, 102 + 301, HERE, HERE), "it never fights again"
    # the one gone to is left out; then a full one behind a hole, over a way; then the farther one, for which no fight waits,
    # over a way too; none left; and later the first again
    field.lay_behind_hole()
    got, ways = [], []
    for tick in (500, 1200, 1850):
        d.s["take"] = None
        d.later_sample(0.0, tick, reads, None, HERE, HERE)
        d.calls[:] = []
        got.append((d.s["loose"] and round(d.s["loose"][1][0], 1), bool(d.s["fallen"]), d.fight(0.0, tick + 1, HERE, HERE)))
        d.calls[:] = []
        # (a volume; a wait; a car that is away; and one in reach, and a step that says stand still)
        for goal, step, car in ((9001, 0, None), ("there", 0, None), ("car", 0, None), ("car", 0, 5), ("there", 1, None)):
            d.s["later_step"], d.s["car_since"] = {"there": (step, 0)}, car
            d.later_walk(0.0, tick + 2, reads, HERE, HERE, goal)
        ways.append(d.calls[:])
        d.later_walk(0.0, tick + 2 + arms.LONG + 1, reads, HERE, HERE, 9001)     # (never come to: given up)
    assert got == [(2.5, False, False), (6.0, False, True), (None, False, True)], got
    assert [[c if isinstance(c, str) else round(c[1], 1) for c in w] for w in ways] == [
        [2.5] * 3 + ["walk"] * 2, [6.0] * 3 + ["walk"] * 2, ["walk"] * 5], ways
    d.s["take"] = None
    d.later_sample(0.0, 102 + arms.AGAIN, reads, None, HERE, HERE)
    assert round(d.s["fallen"][0][0][0], 1) == 3.0, d.s
    for more in ({"rounds": (40, 0)}, {"later": None}, {"take": {"t0": 1}}):
        e = field.unit(**more)
        e.later_sample(0.0, 100, reads, None, HERE, HERE)
        assert e.s["fallen"] == [((1.0, 1.0, 0.0), 5)] and not e.said, (more, e.s)
    d.s["loose"] = None
    d.later_sample(0.0, 9000, {}, None, HERE, HERE)
    assert d.s["fallen"] == [], "a list that is not read gives none"
    return "of 10 things that lie there the one with 60 left, then the full one behind a hole, then 90"


@check
def arms_given_up():
    """A straight walk to one behind a rim is given up once it comes no nearer; one that comes nearer, or is there, goes on.
    After so many that gave it nothing the unit goes on without one, until it has something in hand again or time has
    passed."""
    field = Field()
    field.lay_ten()
    field.lay_behind_hole()
    g, kept = field.unit(), []
    g.take_own = {"t0": 100, "place": (4.0, 0.0, 0.0), "held": None}
    for tick, x in ((100, 0.0), (180, 1.0), (260, 1.1), (280, 1.1)):
        g.s["take"], g.s["fallen"] = g.take_own, []
        kept.append(g.take(tick, (x, 0.0, 0.0), HERE))
    assert kept == [True, True, True, False] and "take" not in g.s and g.calls == ["+0 stick left 0 0"], (kept, g.calls)
    g.take_own = {"t0": 300, "place": (4.0, 0.0, 0.0), "held": None}
    for tick in (300, 300 + 2 * arms.STUCK):
        g.s["take"] = g.take_own
        assert g.take(tick, (3.4, 0.0, 0.0), HERE), "beside it"
    v, went = field.unit(loose_tried=dict((n, 90) for n in range(arms.VAIN))), []
    for tick, left in ((100, 0), (100 + arms.EVERY, 5), (100 + 2 * arms.EVERY, 0)):
        v.s.update({"rounds": (left, 0), "take": None})
        v.later_sample(0.0, tick, field.reads, None, HERE, HERE)
        went.append(bool(v.s["loose"]))
    assert went == [False, True, True] and len(v.s["loose_tried"]) == 1, (went, v.s)


@check
def arms_choice():
    """Between two the unit stays with the one it chose, until the other is nearer by more than a step; it goes up to one and
    not down to it, and not for as much again as it has. An enemy that a car carries is where its body is."""
    two = [(1, (2.0, 0.0, 0.0), 50), (2, (-2.5, 0.0, 0.0), 50)]
    assert [arms.choice(two, (x, 0.0, 0.0), {}, 10, last)[0] for x, last in (
        (0.0, None), (-0.5, 1), (-1.5, 1), (0.2, 2), (1.0, 2))] == [1, 1, 2, 2, 1]
    deep = [(1, (2.0, 0.0, z), 50) for z in (-1.4, 1.4)]        # (up 1.4 is a way; out of a trench as deep there may be none)
    assert not arms.choice(deep[:1], HERE, {}, 10) and arms.choice(deep[1:], HERE, {}, 10)
    assert arms.choice(two, HERE, {}, 10, None, 38)[0] == 1 and arms.choice(two, HERE, {}, 10, None, 39) is None, "for the same again"
    g = Field().unit(actors=[(1, 137, 4, (2.0, 0.0, 4.0), 3, 2.0), (2, 137, 4, (3.0, 0.0, 4.0), 3, 1.0)])
    g.middle_of_actor = lambda reads, a: {1: (2.0, 0.0, 6.4), 2: (3.0, 0.0, 4.2)}[a[0]]
    assert arms.carried(g, {}) == [(1, 137, 4, (2.0, 0.0, 6.4), 3, 2.0), g.s["actors"][1]], arms.carried(g, {})


@check
def arms_few_rounds():
    """With a few rounds left the unit fetches a weapon too, the poorer one into its hand first: where nobody is at it, or
    before the fight goes on where one lies close by, for so long at the most; not while it is hit, one a way off. What is
    left is fired from close by only, and it does not stand at a checkpoint for more than its shield."""
    field = Field()
    for rounds, hit, x, spare in (((7, 4), False, 1.0, True), ((4, 7), False, 1.0, False), ((7, 4), True, 1.0, True),
                                  ((7, 4), True, 4.2, None), ((7, 4), False, 4.2, True), ((40, 4), False, 1.0, None)):
        c = field.unit(rounds=rounds, hit=hit, loose=(9, (x, 0.0, 0.0), 85), fallen=[], loose_went={})
        fights = [bool(c.fight(0.0, 99, HERE, HERE))]
        c.take(100, HERE, HERE)
        c.s["take"] = begun = c.s.get("took")
        fights += [bool(c.fight(0.0, tick, HERE, HERE)) for tick in (101, 101 + arms.FETCH)]
        assert (begun or {}).get("spare") is spare and fights == [x > arms.QUICK or spare is None, spare is None, True], (
            rounds, hit, x, fights)
        few = sum(rounds) <= arms.SCANT
        assert (c.fought["fight_range"], c.fought.get("charge")) == ((arms.NIGH, 1) if few else (9.0, None)), (rounds, c.fought)
        assert c.o is Driver.o, "the rule outlived the fight's step"
        assert c.restored(0.0, 100, HERE) == (0 if few else 300) and c.o is Driver.o, rounds


@check
def arms_kinds():
    """What a weapon is, by its definition: one that fires once a pull is pulled as such from the first, on every level; one
    held for its shots is not; and where the definition is not read the driver goes by what it has seen itself. A blade's
    charge counts for nothing, and one that fires from a charge is counted by that alone: its other count holds what it
    likes."""
    field, quick = Field(), 6
    field.define(quick, 0, 2)
    b, reads = field.unit(), field.reads
    assert b.trigger({}, 100, 0) == [(0, "up right-trigger")] and b.s["trigger"] is False, "pulled with nothing in it"
    b.s["rounds"] = (30, 0)
    for kind, once, pulls in ((ONCE, True, (13, 10)), (quick, True, (6, 3)), (MAGAZINE, False, (12, 5)), (UNREAD, "own", (12, 5)),
                              (BLADE, False, (12, 5))):
        b.actors(0.0, 100, dict(reads, held=2, kind2=kind), HERE, HERE)
        assert b.single() is once and b.calls[-1] == "actors" and b.trigger({}, 100, 0) == pulls, (kind, b.s, b.trigger({}, 100, 0))
    count = dict(reads, kind0=BLADE, c0=80, s0=0.2, kind1=CHARGE, c1=42, s1=0.25, charged1=True, kind2=MAGAZINE, c2=12, s2=0.0,
                 charged2=False)
    assert b.rounds_now(count) == [(0, 1.0), (0, 0.25), (12, 0.0), (None, None)], b.rounds_now(count)
    raw = bytearray(0x240)
    struct.pack_into("<f", raw, arms.CHARGE_SPENT, 0.25)
    struct.pack_into("<2h", raw, arms.COUNTS, 42, 3)
    assert [arms.left_in(bytes(raw), {"charged": c}) for c in (True, False)] == [75, 45]
    # (another level's definitions have the same numbers for other things)
    field.define(MAGAZINE, 18, 1)
    b.actors(0.0, 100, dict(reads, held=2, kind2=MAGAZINE), HERE, HERE)
    was = b.single()
    b.actors(0.0, 100, dict(reads, held=2, kind2=MAGAZINE, volumes=79), HERE, HERE)
    assert (was, b.single()) == (False, True), "kept from the level before"


@check
def arms_grenades():
    """A grenade goes at an armored enemy in range when the unit has one to throw, and not beside a friend. With such a one
    about and hardly a grenade left, the nearest that lies there is gone to before the fight; the unit takes it up as it
    walks over it, and it is not gone to again at once."""
    field, foe = Field(), [5, 62, 3, (4.0, 0.0, 0.0), 3, 0.8]
    d = field.unit(armoured={62}, grenades=(0, 2), actors=[foe])
    thrown = [d.throw({}, tick, HERE, 4.0, foe) for tick in (100, 110, 100 + arms.THROWN)]
    assert thrown == ["press left-trigger 4t", None, "press left-trigger 4t"], thrown
    for more in ({"grenades": (0, 0)}, {"grenades": (1, 0), "actors": [foe, [6, 9, 1, (4.5, 0.5, 0.0), 0, 1.0]]},
                 {"armoured": set(), "actors": [foe]}):
        d.s.update(more)
        assert d.throw({}, 300, HERE, 4.0, foe) == (None if d.s["armoured"] else "own"), more
    field.lay(20, (3.0, 0.0, 0.0), sort=arms.EQUIPMENT)
    field.lay(21, (2.0, 0.0, 0.0), sort=arms.EQUIPMENT, parent=0x1230005)
    field.lay(22, (1.0, 0.0, 3.0), sort=arms.EQUIPMENT)
    hard, reads = [5, 62, 3, (0.0, 6.0, 0.0), 3, 0.8], field.reads
    m = field.unit(armoured={62}, grenades=(1, 0), actors=[hard], rounds=(90, 90), bombs_looked=-100)
    m.later_sample(0.0, 100, reads, None, HERE, HERE)
    assert m.s["bomb"][1] == (3.0, 0.0, 0.0) and "1 lie near" in m.said[-1] and m.fight(0.0, 101, HERE, HERE) is False, (m.s, m.said)
    m.calls[:] = []
    m.later_walk(0.0, 102, reads, HERE, HERE, 9001)
    hard[3] = (0.0, 2.0, 0.0)
    assert m.calls == [("push", 3.0)] and m.fight(0.0, 103, HERE, HERE) is True, m.calls      # (one at its side: that first)
    m.later_walk(0.0, 104, reads, (2.8, 0.0, 0.0), HERE, 9001)
    assert m.s["bomb"] is None and list(m.s["bombs_went"].values()) == [104], m.s
    for change in ({"grenades": (2, 0)}, {"grenades": (0, 0), "armoured": set()}, {"armoured": {62}}):
        m.s.update(change, bombs_looked=-100)
        m.later_sample(0.0, 200, reads, None, HERE, HERE)
        assert m.s["bomb"] is None, change          # (enough of them; none armoured; and the one gone to)


@check
def arms_grenade_given_up():
    """A straight walk to a grenade behind a rim is given up once it comes no nearer, and the grenade is left there. One that
    comes nearer goes on, and so does one that a fight on the way has held up."""
    field = Field()
    for name, steps, given_up in (
            ("behind a rim", ((100, 0.0), (130, 0.5), (160, 0.6), (190, 0.6), (222, 0.6)), 222),
            ("nearer and nearer", ((100, 0.0), (140, 0.5), (180, 1.0), (220, 1.5), (260, 2.0)), None),
            ("a fight on the way", ((100, 0.0), (130, 0.5), (300, 0.5), (340, 0.5), (380, 0.5)), None)):
        g = field.unit(bomb=(20, (3.0, 0.0, 0.0)), bombs_went={}, rounds=(90, 90))
        for tick, x in steps:
            g.later_walk(0.0, tick, field.reads, (x, 0.0, 0.0), HERE, 9001)
        assert (g.s["bomb"] is None, g.s["bombs_went"]) == (bool(given_up), {20: given_up} if given_up else {}), (name, g.s)


class Fight:
    """A unit at the goal "there" beside an armoured enemy (squad 62) and a soft one (squad 68), and what each of its fights
    was given: whom it was shown, how far it steps back, the driver's table, and how far it fires."""

    def __init__(self):
        field = Field()
        self.foe, self.soft = [5, 62, 3, (1.0, 0.0, 0.0), 3, 0.8], [6, 68, 7, (2.0, 0.0, 0.0), 3, 0.9]
        self.seen, self.away, self.listed, self.reach, self.table = [], [], [], [], field.parts.levels.ARMOURED
        d = self.unit = field.unit(goal=1, later_step={}, fight={"blows": 0, "target": 5}, actors=[self.foe, self.soft])
        d.goals = ("here", "there", 9001)
        d.__class__ = with_rules(type("Striker", (Driver,), {"fight": self.blow, "field": field}), field.parts, (Arms,))

    def blow(self, seconds, tick, pos, fw, *more):
        d = self.unit
        self.seen.append([a[0] for a in d.s["actors"]])
        self.away.append(d.o["step_away"])
        self.listed.append(self.table.get("there"))
        self.reach.append(d.o["fight_range"])
        d.s["fight"]["blows"] += 1
        d.s["fight"]["target"] = self.seen[-1][0] if self.seen[-1] else None
        self.soft[5] -= 0.1 if d.s["fight"]["target"] == 6 else 0.0
        return bool(self.seen[-1])

    def go(self, *ticks):
        return [self.unit.fight(0.0, tick, HERE, HERE) for tick in ticks]


@check
def arms_armoured():
    """An enemy from which blows take nothing is left out of the fight while the unit has nothing to fire, and back in it
    after: fired at as far as any, and stepped back from farther. On the way to a volume it is run past, not every moment.
    A third member of its squad, or enough harm to one of them, and blows had only missed it."""
    f = Fight()
    d, armoured, n = f.unit, f.table, arms.BLOWS + 1
    d.fight(0.0, 3000, (-0.5, 0.0, 0.0), HERE)      # (from too far off to count)
    f.go(*range(3010, 3080, 10))
    assert n == 6 and f.seen == [[5, 6]] * n + [[6]] * (8 - n) and d.s["actors"] == [f.foe, f.soft], f.seen
    assert sum("blows took nothing from actor 5" in l for l in d.said) == 1 and not any("actor 6" in l for l in d.said), d.said
    assert f.away == [2.2] * 8 and armoured == {"there": (62,)}, f.away
    d.s["rounds"] = (30, 0)
    f.go(3090)
    assert f.seen[-1] == [5, 6] and (f.away[-1], f.listed[-1]) == (arms.APART, ()), (f.seen[-1], f.away, f.listed)
    assert armoured == {"there": (62,)} and d.o["step_away"] == 2.2 and f.listed[-2] == (62,), (armoured, f.listed)
    d.s["rounds"] = (0, 0)
    f.go(3090 + arms.PAST)
    assert f.seen[-1] == [6] and d.s["armoured"] == {62}, "forgotten"
    d.s["goal"], n, d.calls[:] = 2, len(f.seen), []
    got = f.go(6000, 6010, 6000 + arms.RUN + 300)
    assert got == [False, True, False] and d.calls == ["run", "run"] and len(f.seen) == n + 1 and armoured[9001] == (62,), (got, d.calls)
    assert d.s["actors"] == [f.foe, f.soft]
    d.s["actors"] = [f.foe, f.soft, [7, 62, 3, (9.0, 0.0, 0.0), 0, 1.0], [8, 62, 3, (9.0, 1.0, 0.0), 0, 1.0]]
    f.go(6900)
    assert d.s["armoured"] == set() and armoured == {"there": (), 9001: ()} and f.seen[-1] == [5, 6, 7, 8], (d.s["armoured"], armoured)
    d.s["armoured"], d.s["actors"] = {62}, [f.foe, f.soft]
    for tick, left, marked in ((6910, 0.8, {62}), (6920, 0.7, {62}), (6930, 0.3, set())):
        f.foe[5] = left
        f.go(tick)
        assert d.s["armoured"] == marked, (tick, d.s["armoured"])


@check
def arms_held_still():
    """Where a level's step holds the unit still it fires as far as it can, strikes only at arm's length, and does not go back
    along its trail; a hold on a firm floor is no ship."""
    f = Fight()
    d = f.unit
    assert d.shield(0.0, 8990, HERE, HERE) is True, "it goes back anywhere else"
    f.go(8990)
    d.s["later_step"], d.s["trail"], d.s["retreat"] = {"there": (1, 0)}, [HERE], 8990
    assert d.shield(0.0, 8995, HERE, HERE) is False and "trail" not in d.s and "retreat" not in d.s, "back, where all moves"
    f.go(9000)
    d.s["rounds"] = (9, 0)
    f.go(9010)
    assert f.reach == [9.0, 2.2, arms.HELD_RANGE] and d.o["fight_range"] == 9.0, f.reach
    d.later_level = lambda: {"waits": {"there": (("hold", 1),), arms.FIRM[0]: (("hold", 1),)}}
    assert [arms.step_of(d, g) for g in ("there", arms.FIRM[0], 9001)] == ["hold", "stand", None]
