"""Test how driver_rules/armoured.py recognizes enemies that take little damage from frontal attacks.
Check when the driver fights them, runs past them, throws grenades or goes looking for more."""

from winplay.driver_rules import armoured
from winplay.tests.support import check
from winplay.tests.arms_worlds import HERE, SWARM, Actor, Field, Fight


@check
def armoured_grenades():
    """A grenade goes at an armored enemy in range when the unit has one ready and no friend is beside the enemy.
    The unit waits THROW_EVERY ticks between throws. With such an enemy about and hardly a grenade left, it treats
    the nearest eligible loose equipment as a grenade. It goes for it before fighting if it is within GRENADE_FIRST
    and no enemy is within ENEMY_BESIDE. It walks over it to try to pick it up and does not go to it again at once."""
    field, foe = Field(), Actor(5, 62, 3, (4.0, 0.0, 0.0), 3, 0.8)
    d = field.unit(armoured={62}, grenades=(0, 2), actors=[foe])
    thrown = [d.throw({}, tick, HERE, 4.0, foe) for tick in (100, 110, 100 + armoured.THROW_EVERY)]
    assert thrown == ["press left-trigger 4t", None, "press left-trigger 4t"], thrown
    for more in ({"grenades": (0, 0)}, {"grenades": (1, 0), "actors": [foe, Actor(6, 9, 1, (4.5, 0.5, 0.0), 0, 1.0)]},
                 {"armoured": set(), "actors": [foe]}):
        d.s.update(more)
        assert d.throw({}, 300, HERE, 4.0, foe) == (None if d.s["armoured"] else "own"), more
    field.lay(20, (3.0, 0.0, 0.0), sort=armoured.EQUIPMENT_KIND)
    field.lay(21, (2.0, 0.0, 0.0), sort=armoured.EQUIPMENT_KIND, parent=0x1230005)
    field.lay(22, (1.0, 0.0, 3.0), sort=armoured.EQUIPMENT_KIND)
    hard, reads = Actor(5, 62, 3, (0.0, 6.0, 0.0), 3, 0.8), field.reads
    m = field.unit(armoured={62}, grenades=(1, 0), actors=[hard], rounds=(90, 90), bombs_looked=-100)
    m.later_sample(0.0, 100, reads, None, HERE, HERE)
    assert m.s["bomb"].place == (3.0, 0.0, 0.0) and "1 lie near" in m.said[-1] and m.fight(0.0, 101, HERE, HERE) is False, (m.s, m.said)
    m.calls[:] = []
    m.later_walk(0.0, 102, reads, HERE, HERE, 9001)
    m.s["actors"] = [hard._replace(place=(0.0, 2.0, 0.0))]
    assert m.calls == [("push", 3.0)] and m.fight(0.0, 103, HERE, HERE) is True, m.calls      # (one at its side: that first)
    m.later_walk(0.0, 104, reads, (2.8, 0.0, 0.0), HERE, 9001)
    assert m.s["bomb"] is None and list(m.s["bombs_went"].values()) == [104], m.s
    for change in ({"grenades": (2, 0)}, {"grenades": (0, 0), "armoured": set()}, {"armoured": {62}}):
        m.s.update(change, bombs_looked=-100)
        m.later_sample(0.0, 200, reads, None, HERE, HERE)
        assert m.s["bomb"] is None, change          # (enough of them; none armoured; and the one gone to)


@check
def armoured_stocks_up():
    """In the quiet before a place that sends in the next enemies the unit fetches grenades with nobody armoured about, until
    it has enough. It leaves them with somebody near, after a hit, and before any other place."""
    field, before = Field(), min(goal for goal in armoured.CLEAR if isinstance(goal, int))
    near, far = (Actor(5, 62, 3, (0.0, 3.0 * (armoured.MUCH_NEARER + more), 0.0), 0, 1.0) for more in (-0.1, 0.1))
    field.lay(20, (3.0, 0.0, 0.0), sort=armoured.EQUIPMENT_KIND)
    handle, = (handle for handle, listed, *_ in field.unit().pool(field.reads) if listed)
    for name, change, fetches in (
            ("quiet", {}, True), ("one short", {"grenades": (2, armoured.GRENADES_STOCK - 3)}, True),
            ("enough", {"grenades": (armoured.GRENADES_STOCK, 0)}, False),
            ("somebody near", {"actors": [near]}, False), ("somebody farther off", {"actors": [far]}, True),
            ("just hit", {"hit": True}, False), ("another place", {"goal": 1}, False), ("not read", {"grenades": None}, False),
            ("taken a while ago", {"bombs_went": {handle: 90}}, False),
            ("taken in the life before", {"bombs_went": {handle: 900}}, True)):
        unit = field.unit(**{"grenades": (0, 0), "actors": [], "goal": 0, "bombs_looked": -100, **change})
        unit.goals = (before, 1)
        unit.later_sample(0.0, 100, field.reads, None, HERE, HERE)
        assert bool(unit.s["bomb"]) == fetches, (name, unit.s["bomb"])


@check
def armoured_grenade_given_up():
    """A straight walk to a grenade behind a rim is given up once it comes no nearer, and the grenade is left there. One that
    comes nearer goes on, and so does one that a fight on the way has held up."""
    field = Field()
    for name, steps, given_up in (
            ("behind a rim", ((100, 0.0), (130, 0.5), (160, 0.6), (190, 0.6), (222, 0.6)), 222),
            ("nearer and nearer", ((100, 0.0), (140, 0.5), (180, 1.0), (220, 1.5), (260, 2.0)), None),
            ("a fight on the way", ((100, 0.0), (130, 0.5), (300, 0.5), (340, 0.5), (380, 0.5)), None)):
        g = field.unit(bomb=armoured.Grenade(20, (3.0, 0.0, 0.0)), bombs_went={}, rounds=(90, 90))
        for tick, x in steps:
            g.later_walk(0.0, tick, field.reads, (x, 0.0, 0.0), HERE, 9001)
        assert (g.s["bomb"] is None, g.s["bombs_went"]) == (bool(given_up), {20: given_up} if given_up else {}), (name, g.s)


@check
def armoured_missing():
    """Check whether a squad stays marked as armored when a strength reading is missing.
    The driver substitutes 0 for missing previous strength and 9 for missing current strength.
    A reading outside that range can still show enough damage to clear the mark."""
    for before, now, marked in ((1.0, None, True), (None, 1.0, True), (10.0, None, False), (None, -1.0, False)):
        f = Fight()
        previous = {} if before is None else {f.foe.record: before}
        f.unit.s.update(armoured={f.foe.squad}, hard_left=previous)
        hard = f.unit.note_armoured(3000, [f.foe._replace(left=now)])
        assert (f.foe.squad in hard) == marked, (before, now, hard)


@check
def armoured_fight():
    """Check how the driver recognizes an armored squad and changes how it fights.
    Repeated blows that do no damage at close range mark the squad as armored.
    The unit ignores that enemy when out of ammunition. With ammunition it fires at the usual
    range and backs away farther. On the way to a volume it can run past, with a pause between runs.
    A third squad member or enough damage to a member clears the mark because the blows may have missed."""
    f = Fight()
    d, table, n = f.unit, f.table, armoured.BLOWS + 1
    d.fight(0.0, 3000, (-0.5, 0.0, 0.0), HERE)      # (from too far off to count)
    f.go(*range(3010, 3080, 10))
    assert n == 6 and f.seen == [[5, 6]] * n + [[6]] * (8 - n) and d.s["actors"] == [f.foe, f.soft], f.seen
    assert sum("blows took nothing from actor 5" in l for l in d.said) == 1 and not any("actor 6" in l for l in d.said), d.said
    assert f.away == [2.2] * 8 and table == {"there": (62,)}, f.away
    # With ammunition the fight is shown the enemy again, keeps farther from it and finds it off the driver's table.
    d.s["rounds"] = (30, 0)
    f.go(3090)
    assert f.seen[-1] == [5, 6] and (f.away[-1], f.listed[-1]) == (armoured.KEEP_APART, ()), (f.seen[-1], f.away, f.listed)
    assert table == {"there": (62,)} and d.o["step_away"] == 2.2 and f.listed[-2] == (62,), (table, f.listed)
    # Out of ammunition, and the blows are forgotten: the squad stays marked.
    d.s["rounds"] = (0, 0)
    f.go(3090 + armoured.BLOWS_KEPT)
    assert f.seen[-1] == [6] and d.s["armoured"] == {62}, "forgotten"
    # On the way to volume 9001 the unit runs past the enemy, and again only after RUN_PAUSE.
    d.s["goal"], n, d.calls[:] = 2, len(f.seen), []
    got = f.go(6000, 6010, 6000 + armoured.RUN_TICKS + armoured.RUN_PAUSE)
    assert got == [False, True, False] and d.calls == ["run", "run"] and len(f.seen) == n + 1 and table[9001] == (62,), (got, d.calls)
    assert d.s["actors"] == [f.foe, f.soft]
    # A third member of the squad clears the mark.
    d.s["actors"] = [f.foe, f.soft, Actor(7, 62, 3, (9.0, 0.0, 0.0), 0, 1.0), Actor(8, 62, 3, (9.0, 1.0, 0.0), 0, 1.0)]
    f.go(6900)
    assert d.s["armoured"] == set() and table == {"there": (), 9001: ()} and f.seen[-1] == [5, 6, 7, 8], (d.s["armoured"], table)
    # So does a loss of HARM or more between two looks, but not a smaller one.
    d.s["armoured"], d.s["actors"] = {62}, [f.foe, f.soft]
    for tick, left, marked in ((6910, 0.8, {62}), (6920, 0.7, {62}), (6930, 0.3, set())):
        f.change("foe", left=left)
        f.go(tick)
        assert d.s["armoured"] == marked, (tick, d.s["armoured"])


@check
def armoured_is_no_creature():
    """Check that ineffective blows do not mark a small creature or an enemy with an unknown squad as armored.
    Blows can pass over a small creature without hurting it.
    At a goal with a known armored pair, the driver marks the listed squads as armored."""
    for squad in (SWARM, None):
        f = Fight()
        d, goal = f.unit, min(armoured.KNOWN)
        d.s["actors"] = [f.foe._replace(squad=squad)]
        f.go(*range(3000, 3010 + 10 * armoured.BLOWS, 10))
        assert d.s["armoured"] == set() and not any("blows took nothing" in line for line in d.said), (squad, d.said)
        d.goals, d.s["goal"] = ("here", goal, "there"), 1
        f.go(3200)
        assert d.s["armoured"] == set(armoured.KNOWN[goal]), (squad, d.s["armoured"])


@check
def armoured_passed():
    """Check that a unit with ammunition runs past an armored enemy on its way to a volume
    once no other enemy is nearby. At the goals in the last hall of level 12, the driver
    recognizes the armored pair and keeps that designation even after they take damage."""
    f = Fight()
    d, goal = f.unit, min(armoured.KNOWN)
    pair = Actor(5, armoured.KNOWN[goal][0], 3, (1.0, 0.0, 0.0), 3, 0.8)
    d.goals, d.s["rounds"], d.s["goal"] = ("here", goal, "there"), (30, 0), 1
    d.s["actors"] = [pair, f.soft]
    assert f.go(3000) == [True] and d.calls == [] and d.s["armoured"] == {pair.squad}, (d.calls, d.s["armoured"])
    d.s["actors"] = [pair._replace(left=0.3), Actor(6, 68, 3, (armoured.NEAR + 1.0, 0.0, 0.0), 0, 0.9)]
    assert f.go(3010) == [False] and d.calls == ["run"] and d.s["armoured"] == {pair.squad}, (d.calls, d.s["armoured"])
    d.s["goal"] = 2
    assert f.go(3010 + armoured.RUN_TICKS + armoured.RUN_PAUSE) == [True] and d.calls == ["run"], d.calls    # (no volume to run to)
