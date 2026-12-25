"""port/winplay/tests/test_rule_arms.py: driver_rules/arms.py: the weapons that lie about, and an armoured enemy."""

import struct

from winplay.driver_rules import arms, with_rules
from winplay.driver_rules.arms import Arms
from winplay.tests.support import check


@check
def driven_loose_arms():
    """With its weapons all but dry the driver is given the nearest loaded weapon that nobody carries, by the game's own
    list, in place of the falls it remembers; a fight fought with nothing waits for one close by; one gone to is not gone to
    again at once; and with rounds left, or on an earlier level, nothing changes. What a weapon is it reads from its
    definition."""
    pool, table = 0x10000, 0x80000
    held, records = {}, {}

    def define(kind, most=0, does=0, triggers=1, barrel=0, recovers=0.05):
        at = 0x90000 + 0x1000 * kind
        records.update({table + 16 * kind + 8: struct.pack("<I", at), at + 0x900 + arms.MOST: struct.pack("<h", most),
                        at + 0xa00 + arms.TRIGGER: struct.pack("<2h", does, barrel),
                        at + 0xb00 + arms.BARREL * barrel + arms.RECOVERS: struct.pack("<f", recovers),
                        at + arms.LISTS: struct.pack("<iIiIiI", 1 if most else 0, at + 0x900, triggers, at + 0xa00, 2 * triggers, at + 0xb00)})
    define(7, 30)
    define(8)
    define(9)
    define(10, 18, 4, barrel=1, recovers=0.35)
    define(33, triggers=0)              # (a blade)

    def lay(i, place, rounds=(0, 0), spent=0.0, kind=7, sort=2, parent=0xffffffff, flags=1):
        raw = bytearray(0x240)
        struct.pack_into("<I", raw, 0, kind)
        struct.pack_into("<I", raw, arms.PARENT, parent)
        struct.pack_into("<3f", raw, arms.PLACE, *place)
        struct.pack_into("<f", raw, arms.SPENT, spent)
        struct.pack_into("<2h", raw, arms.COUNTS, *rounds)
        records[0x20000 + 0x1000 * i], held[i] = bytes(raw), (0x100 + i, flags, sort, 0, 0x20000 + 0x1000 * i)

    class Own:
        """What the rule finds of the driver, and what it calls."""
        o = {"step_away": 2.2, "melee": 1.5, "fight_range": 9.0, "fight_near": 4.0}

        def __init__(self):
            self.s, self.said, self.calls = {"later": 112, "play": 0.0, "rounds": (0, 0), "fallen": [((1.0, 1.0, 0.0), 5)]}, [], []

        def memory(self, at, size):
            if at == pool:
                return b"".join(struct.pack("<HBBII", *held.get(i, (0, 0, 0, 0, 0))) for i in range(2048))[:size]
            return records[at][:size] if at in records else None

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
            return to[0] != 2.5                 # (a hole before the one at 2.5)

        def throw(self, f, tick, pos, d, a):
            return "own"

        def take(self, tick, pos, fw):
            self.s["took"] = self.s.get("take")             # (what the rule has begun before it)
            self.s["take"] = {"t0": tick, "place": self.s["fallen"].pop()[0]} if self.s["fallen"] else getattr(self, "take_own", None)
            return bool(self.s["take"])

        def fight(self, seconds, tick, pos, fw, stand=False):
            self.calls.append("fight")
            self.fought = self.o
            return True
    armoured = {}
    names = {"ARMOURED": armoured, "HELD": "held", "POOL": "pool", "VOLUMES": "volumes", "magazine_specs": lambda i: ["kind%d" % i],
             "charged": lambda reads, i: reads.get("charged%d" % i), "weapon_specs": lambda i: ("h%d" % i, "c%d" % i, "s%d" % i),
             "rounds": lambda reads, blade=None: [(reads.get("c%d" % i), reads.get("s%d" % i)) for i in range(4)]}
    Unit = with_rules(Own, names, (Arms,))
    assert with_rules(Own, {}, (Arms,)) is Own and issubclass(Unit, Arms) and with_rules(Unit, names, (Arms,)) is Unit, \
        "added without the list, or twice"
    here, reads = (0.0, 0.0, 0.0), {"pool": pool, arms.TABLE: table, "volumes": 112}
    lay(3, (1.0, 0.0, 0.0))                                     # (empty, by a definition whose weapons have magazines)
    lay(4, (1.5, 0.0, 0.0), (0, 30), parent=0x1230005)          # (somebody carries it)
    lay(5, (1.2, 0.0, 0.0), (0, 30), sort=0)                    # (no weapon)
    lay(6, (1.2, 0.0, 0.0), (0, 30), flags=0)                   # (a free place of the list)
    lay(7, (1.0, 0.0, 3.0), (60, 30))                           # (a floor above)
    lay(8, (6.0, 0.0, 0.1), (60, 30))
    lay(9, (3.0, 0.0, 0.1), spent=0.4, kind=8)                  # (sixty hundredths of a charge)
    lay(10, (2.0, 0.0, 0.0), (0, 5))                            # (not worth the way)
    lay(14, (0.6, 0.0, 0.0), (0, 30), kind=12)                  # (its definition cannot be read)
    lay(13, (0.4, 0.0, 0.0), (0, 80), kind=33)                  # (a blade)
    d = Unit()
    for later, have, spent in ((112, (0, 0), True), (112, (0, None), True), (112, (0, 9), False), (None, (0, 0), False)):
        d.s.update({"later": later, "rounds": have, "fresh": 5})        # (one just picked up, by what is read of it)
        assert d.dry() is spent, (later, have)
    d.s.update({"later": 112, "rounds": (0, 0)})
    d.s.pop("fresh")
    d.later_sample(0.0, 100, reads, None, here, here)
    assert d.s["fallen"] == [((3.0, 0.0, struct.unpack("<f", struct.pack("<f", 0.1))[0]), 100)] and d.calls == ["sample"], d.s
    assert len(d.said) == 1 and "5 weapons lie about: one with 60" in d.said[0], d.said
    assert not d.fight(0.0, 101, here, here) and d.calls == ["sample"], "it fought with nothing, a weapon 3.0 away"
    assert d.take(102, here, here) and not d.fight(0.0, 103, here, here), d.s
    assert d.fight(0.0, 102 + 301, here, here), "it never fights again"
    # the one gone to is left out; then a full one behind a hole, over a way; then the farther one, for which no fight waits,
    # over a way too; none left; and later the first again
    lay(11, (2.5, 0.0, 0.0), kind=8)
    got, ways = [], []
    for tick in (500, 1200, 1850):
        d.s["take"] = None
        d.later_sample(0.0, tick, reads, None, here, here)
        d.calls[:] = []
        got.append((d.s["loose"] and round(d.s["loose"][1][0], 1), bool(d.s["fallen"]), d.fight(0.0, tick + 1, here, here)))
        d.calls[:] = []
        # (a volume; a wait; a car that is away; and one in reach, and a step that says stand still)
        for goal, step, car in ((9001, 0, None), ("there", 0, None), ("car", 0, None), ("car", 0, 5), ("there", 1, None)):
            d.s["later_step"], d.s["car_since"] = {"there": (step, 0)}, car
            d.later_walk(0.0, tick + 2, reads, here, here, goal)
        ways.append(d.calls[:])
        d.later_walk(0.0, tick + 2 + arms.LONG + 1, reads, here, here, 9001)     # (never come to: given up)
    assert got == [(2.5, False, False), (6.0, False, True), (None, False, True)], got
    assert [[c if isinstance(c, str) else round(c[1], 1) for c in w] for w in ways] == [
        [2.5] * 3 + ["walk"] * 2, [6.0] * 3 + ["walk"] * 2, ["walk"] * 5], ways
    d.s["take"] = None
    d.later_sample(0.0, 102 + arms.AGAIN, reads, None, here, here)
    assert round(d.s["fallen"][0][0][0], 1) == 3.0, d.s
    # a straight walk to one behind a rim is given up once it comes no nearer; one that comes nearer, or is there, goes on
    g, kept = Unit(), []
    g.take_own = {"t0": 100, "place": (4.0, 0.0, 0.0), "held": None}
    for tick, x in ((100, 0.0), (180, 1.0), (260, 1.1), (280, 1.1)):
        g.s["take"], g.s["fallen"] = g.take_own, []
        kept.append(g.take(tick, (x, 0.0, 0.0), here))
    assert kept == [True, True, True, False] and "take" not in g.s and g.calls == ["+0 stick left 0 0"], (kept, g.calls)
    g.take_own = {"t0": 300, "place": (4.0, 0.0, 0.0), "held": None}
    for tick in (300, 300 + 2 * arms.STUCK):
        g.s["take"] = g.take_own
        assert g.take(tick, (3.4, 0.0, 0.0), here), "beside it"
    # after so many that gave it nothing it goes on without one, until it has something in hand again or time has passed
    v, went = Unit(), []
    v.s["loose_tried"] = dict((n, 90) for n in range(arms.VAIN))
    for tick, left in ((100, 0), (100 + arms.EVERY, 5), (100 + 2 * arms.EVERY, 0)):
        v.s.update({"rounds": (left, 0), "take": None})
        v.later_sample(0.0, tick, reads, None, here, here)
        went.append(bool(v.s["loose"]))
    assert went == [False, True, True] and len(v.s["loose_tried"]) == 1, (went, v.s)
    # one carried along by a car is where its body is, not where the game noted it last; one that walks is let be
    g.middle_of_actor = lambda reads, a: {1: (2.0, 0.0, 6.4), 2: (3.0, 0.0, 4.2)}[a[0]]
    g.s["actors"] = [(1, 137, 4, (2.0, 0.0, 4.0), 3, 2.0), (2, 137, 4, (3.0, 0.0, 4.0), 3, 1.0)]
    assert arms.carried(g, {}) == [(1, 137, 4, (2.0, 0.0, 6.4), 3, 2.0), g.s["actors"][1]], arms.carried(g, {})
    # between two it stays with the one it chose, until the other is nearer by more than a step
    two = [(1, (2.0, 0.0, 0.0), 50), (2, (-2.5, 0.0, 0.0), 50)]
    assert [arms.choice(two, (x, 0.0, 0.0), {}, 10, last)[0] for x, last in ((0.0, None), (-0.5, 1), (-1.5, 1), (0.2, 2), (1.0, 2))] == [1, 1, 2, 2, 1]
    deep = [(1, (2.0, 0.0, z), 50) for z in (-1.4, 1.4)]          # (up 1.4 is a way; out of a trench as deep there may be none)
    assert not arms.choice(deep[:1], here, {}, 10) and arms.choice(deep[1:], here, {}, 10)
    assert arms.choice(two, here, {}, 10, None, 38)[0] == 1 and arms.choice(two, here, {}, 10, None, 39) is None, "for the same again"
    for more in ({"rounds": (40, 0)}, {"later": None}, {"take": {"t0": 1}}):
        e = Unit()
        e.s.update(more)
        e.later_sample(0.0, 100, reads, None, here, here)
        assert e.s["fallen"] == [((1.0, 1.0, 0.0), 5)] and not e.said, (more, e.s)
    # with a few rounds left the unit fetches one too, the poorer weapon into its hand first: where nobody is at it, or before the
    # fight goes on where one lies close by, for so long at the most; not while it is hit, one a way off
    for rounds, hit, x, spare in (((7, 4), False, 1.0, True), ((4, 7), False, 1.0, False), ((7, 4), True, 1.0, True),
                                  ((7, 4), True, 4.2, None), ((7, 4), False, 4.2, True), ((40, 4), False, 1.0, None)):
        c = Unit()
        c.s.update({"rounds": rounds, "hit": hit, "loose": (9, (x, 0.0, 0.0), 85), "fallen": [], "loose_went": {}})
        c.take_own = None
        fights = [bool(c.fight(0.0, 99, here, here))]
        c.take(100, here, here)
        c.s["take"] = begun = c.s.get("took")
        fights += [bool(c.fight(0.0, tick, here, here)) for tick in (101, 101 + arms.FETCH)]
        assert (begun or {}).get("spare") is spare and fights == [x > arms.QUICK or spare is None, spare is None, True], (rounds, hit, x, fights)
        # (and what is left is fired from close by only, by a unit that goes up for a blow after the first burst)
        assert (c.fought["fight_range"], c.fought.get("charge")) == ((9.0, None) if sum(rounds) > arms.SCANT else (arms.NIGH, 1)), (rounds, c.fought)
        assert c.o is Own.o, "the rule outlived the fight's step"
        # (nor does it stand at a checkpoint for more than its shield)
        assert c.restored(0.0, 100, here) == (0 if sum(rounds) <= arms.SCANT else 300) and c.o is Own.o, rounds
    # on the third level the driver's own rule goes to where enemies fell: it is told of those places that have something to fire,
    # and not again of the one it has gone to; not with rounds left, and not on the sixth
    for volumes, rounds, places in ((52, (0, 0), [3.0, 2.5, 6.0]), (52, (9, 0), [1.0]), (123, (0, 0), [1.0])):
        c = Unit()
        c.s.update({"later": None, "rounds": rounds})
        c.actors(0.0, 100, dict(reads, volumes=volumes), here, here)
        assert sorted(round(x[0][0], 1) for x in c.s["fallen"]) == sorted(places), (volumes, rounds, c.s["fallen"])
        if len(places) > 1:
            c.take(101, here, here)
            c.s["take"] = None
            c.actors(0.0, 100 + arms.EVERY, dict(reads, volumes=volumes), here, here)
            assert len(c.s["fallen"]) == len(places) - 1, c.s["fallen"]
    # what a weapon is: one that fires once a pull is pulled as such from the first, on every level; one held for its shots is not;
    # and where the definition is not read the driver goes by what it has seen itself. A blade's charge counts for nothing, and
    # one that fires from a charge is counted by that alone: its other count holds what it likes
    b = Unit()
    define(6, 0, 2)
    assert b.trigger({}, 100, 0) == [(0, "up right-trigger")] and b.s["trigger"] is False, "pulled with nothing in it"
    b.s["rounds"] = (30, 0)
    for kind, once, pulls in ((10, True, (13, 10)), (6, True, (6, 3)), (7, False, (12, 5)), (12, "own", (12, 5)), (33, False, (12, 5))):
        b.actors(0.0, 100, dict(reads, held=2, kind2=kind), here, here)
        assert b.single() is once and b.calls[-1] == "actors" and b.trigger({}, 100, 0) == pulls, (kind, b.s, b.trigger({}, 100, 0))
    b.actors(0.0, 100, dict(reads, kind0=33, kind1=9, kind2=7), here, here)
    count = {"kind0": 33, "c0": 80, "s0": 0.2, "kind1": 9, "c1": 42, "s1": 0.25, "charged1": True, "kind2": 7, "c2": 12, "s2": 0.0, "charged2": False}
    assert names["rounds"](count) == [(0, 1.0), (0, 0.25), (12, 0.0), (None, None)], names["rounds"](count)
    raw = bytearray(0x240)
    struct.pack_into("<f", raw, arms.SPENT, 0.25)
    struct.pack_into("<2h", raw, arms.COUNTS, 42, 3)
    assert [arms.left_in(bytes(raw), {"charged": c}) for c in (True, False)] == [75, 45]
    # (another level's definitions have the same numbers for other things)
    define(7, 18, 1)
    b.actors(0.0, 100, dict(reads, held=2, kind2=7), here, here)
    was = b.single()
    b.actors(0.0, 100, dict(reads, held=2, kind2=7, volumes=79), here, here)
    assert (was, b.single()) == (False, True), "kept from the level before"
    define(7, 30)
    # a grenade at an armoured one, as long as the unit has any, and not beside a friend
    d.s.update({"armoured": {62}, "grenades": (0, 2), "actors": [[5, 62, 3, (4.0, 0.0, 0.0), 3, 0.8]]})
    foe, thrown = d.s["actors"][0], [d.throw({}, tick, here, 4.0, d.s["actors"][0]) for tick in (100, 110, 100 + arms.THROWN)]
    assert thrown == ["press left-trigger 4t", None, "press left-trigger 4t"], thrown
    for more in ({"grenades": (0, 0)}, {"grenades": (1, 0), "actors": [foe, [6, 9, 1, (4.5, 0.5, 0.0), 0, 1.0]]}, {"armoured": set(), "actors": [foe]}):
        d.s.update(more)
        assert d.throw({}, 300, here, 4.0, foe) == (None if d.s["armoured"] else "own"), more
    # a hold on a firm floor is no ship
    f = Unit()
    f.later_level = lambda: {"waits": {"there": (("hold", 1),), arms.FIRM[0]: (("hold", 1),)}}
    assert [arms.step_of(f, g) for g in ("there", arms.FIRM[0], 9001)] == ["hold", "stand", None]
    # with an armoured one about and hardly a grenade left the nearest that lies there is gone to, before the fight; the
    # unit takes it up as it walks over it, and it is not gone to again
    lay(20, (3.0, 0.0, 0.0), sort=arms.GRENADE)
    lay(21, (2.0, 0.0, 0.0), sort=arms.GRENADE, parent=0x1230005)
    lay(22, (1.0, 0.0, 3.0), sort=arms.GRENADE)
    m, hard = Unit(), [5, 62, 3, (0.0, 6.0, 0.0), 3, 0.8]
    m.s.update({"armoured": {62}, "grenades": (1, 0), "actors": [hard], "rounds": (90, 90), "bombs_looked": -100})
    m.later_sample(0.0, 100, reads, None, here, here)
    assert m.s["bomb"][1] == (3.0, 0.0, 0.0) and "1 lie near" in m.said[-1] and m.fight(0.0, 101, here, here) is False, (m.s, m.said)
    m.calls[:] = []
    m.later_walk(0.0, 102, reads, here, here, 9001)
    hard[3] = (0.0, 2.0, 0.0)
    assert m.calls == [("push", 3.0)] and m.fight(0.0, 103, here, here) is True, m.calls      # (one at its side: that first)
    m.later_walk(0.0, 104, reads, (2.8, 0.0, 0.0), here, 9001)
    assert m.s["bomb"] is None and list(m.s["bombs_went"].values()) == [104], m.s
    for change in ({"grenades": (2, 0)}, {"grenades": (0, 0), "armoured": set()}, {"armoured": {62}}):
        m.s.update(change, bombs_looked=-100)
        m.later_sample(0.0, 200, reads, None, here, here)
        assert m.s["bomb"] is None, change          # (enough of them; none armoured; and the one gone to)
    for i in (20, 21, 22):
        del held[i]
    armoured.clear()
    # blows that take nothing: the enemy is left out of the fight while the unit has nothing, and back in it after
    d.s.update({"loose": None, "take": None, "fight": {"blows": 0, "target": 5}})
    far, reach, listed = [], [], []
    seen, foe, soft = [], [5, 62, 3, (1.0, 0.0, 0.0), 3, 0.8], [6, 68, 7, (2.0, 0.0, 0.0), 3, 0.9]
    d.s["actors"] = [foe, soft]
    Own.goals, d.s["goal"] = ("here", "there", 9001), 1
    d.s["later_step"] = {}

    def blow(self, *more):
        seen.append([a[0] for a in self.s["actors"]])
        far.append(self.o["step_away"])
        listed.append(armoured.get("there"))
        reach.append(self.o["fight_range"])
        self.s["fight"]["blows"] += 1
        self.s["fight"]["target"] = seen[-1][0] if seen[-1] else None
        soft[5] -= 0.1 if self.s["fight"]["target"] == 6 else 0.0
        return bool(seen[-1])
    d.__class__ = with_rules(type("Striker", (Own,), {"fight": blow}), names, (Arms,))
    for tick in range(3000, 3080, 10):          # (the first from too far off to count)
        d.fight(0.0, tick, (-0.5, 0.0, 0.0) if tick == 3000 else here, here)
    n = arms.BLOWS + 1
    assert n == 6 and seen == [[5, 6]] * n + [[6]] * (8 - n) and d.s["actors"] == [foe, soft], seen
    assert sum("blows took nothing from actor 5" in l for l in d.said) == 1 and not any("actor 6" in l for l in d.said), d.said
    assert far == [2.2] * 8 and armoured == {"there": (62,)}, far
    # with rounds in hand it is fired at as far as any, stepped back from, and for that out of the driver's own table
    d.s["rounds"] = (30, 0)
    d.fight(0.0, 3090, here, here)
    assert seen[-1] == [5, 6] and (far[-1], listed[-1]) == (arms.APART, ()), (seen[-1], far, listed)
    assert armoured == {"there": (62,)} and d.o["step_away"] == 2.2 and listed[-2] == (62,), (armoured, listed)
    d.s["rounds"] = (0, 0)
    d.fight(0.0, 3090 + arms.PAST, here, here)
    assert seen[-1] == [6] and d.s["armoured"] == {62}, "forgotten"
    # on the way to a volume it is run past, not every moment, and known there from the first
    d.s["goal"], n, d.calls[:] = 2, len(seen), []
    got = [d.fight(0.0, tick, here, here) for tick in (6000, 6010, 6000 + arms.RUN + 300)]
    assert got == [False, True, False] and d.calls == ["run", "run"] and len(seen) == n + 1 and armoured[9001] == (62,), (got, d.calls)
    assert d.s["actors"] == [foe, soft]
    # a third of its squad, or harm to one of it: blows had only missed it
    d.s["actors"] = [foe, soft, [7, 62, 3, (9.0, 0.0, 0.0), 0, 1.0], [8, 62, 3, (9.0, 1.0, 0.0), 0, 1.0]]
    d.fight(0.0, 6900, here, here)
    assert d.s["armoured"] == set() and armoured == {"there": (), 9001: ()} and seen[-1] == [5, 6, 7, 8], (d.s["armoured"], armoured)
    d.s["armoured"], d.s["actors"] = {62}, [foe, soft]
    for tick, left, marked in ((6910, 0.8, {62}), (6920, 0.7, {62}), (6930, 0.3, set())):
        foe[5] = left
        d.fight(0.0, tick, here, here)
        assert d.s["armoured"] == marked, (tick, d.s["armoured"])
    d.s["goal"] = 1
    # where a level's step holds the unit still, as far as it can fire
    assert d.shield(0.0, 8990, here, here) is True, "it goes back anywhere else"
    d.s["later_step"], d.s["trail"], d.s["retreat"] = {"there": (1, 0)}, [here], 8990
    assert d.shield(0.0, 8995, here, here) is False and "trail" not in d.s and "retreat" not in d.s, "back, where all moves"
    d.fight(0.0, 9000, here, here)
    d.s["rounds"] = (9, 0)
    d.fight(0.0, 9010, here, here)
    assert set(reach[:-2]) == {9.0} and reach[-2:] == [2.2, arms.HELD_RANGE] and d.o["fight_range"] == 9.0, reach
    d.s["rounds"] = (0, 0)
    d.s["loose"] = None
    d.later_sample(0.0, 9000, {}, None, here, here)
    assert d.s["fallen"] == [], "a list that is not read gives none"
    return "of 9 things that lie there the one with 60 left, then the full one behind a hole, then 90"
