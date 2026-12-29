"""port/winplay/tests/test_rule_arms.py: checks of driver_rules/arms.py: which weapon that lies about the unit fetches, and
how it fires the ones it has.

Begin with arms_loose, the search and the way to a weapon. arms_few_rounds and arms_one_only check when low rounds are
reason enough to go. arms_on_a_car, arms_not_from_a_kept_place and arms_held_still check what changes where the level
keeps the unit. The stand-in driver and the weapons on the floor are Driver and Field in arms_worlds.py."""

import struct
from types import SimpleNamespace

from winplay.driver_rules import arms, with_rules
from winplay.driver_rules.arms import Arms
from winplay.tests.support import check
from winplay.tests.arms_worlds import (
    BLADE, CHARGE, HERE, MAGAZINE, Actor, Driver, Field, Fight, Vitality)
from winplay.tests.own_driver import driver_with


@check
def arms_join():
    """Check that the driver gets the Arms rule only when the required weapon readers are available.
    Applying the rule again returns the same driver class."""
    field = Field()
    unit = type(field.unit())
    assert with_rules(Driver, SimpleNamespace(), (Arms,)) is Driver and issubclass(unit, Arms) and \
        with_rules(unit, field.parts, (Arms,)) is unit, "added without the driver's list, or twice"


@check
def arms_dry():
    """A unit is dry when it has nothing left to fire. On the later levels the readings of its weapons decide that, also with
    one just picked up; before them the driver's own answer holds."""
    d = Field().unit(fresh=5)
    for later, have, spent in ((112, (0, 0), True), (112, (0, None), True), (112, (0, 9), False), (None, (0, 0), False)):
        d.s.update({"later": later, "rounds": have})
        assert d.dry() is spent, (later, have)


@check
def arms_loose():
    """Check how the driver finds a weapon when ammunition runs low.
    It searches the game's list of uncarried weapons instead of relying on where it remembers
    weapons falling. It chooses the nearest worthwhile weapon and skips recent attempts.
    An empty-handed unit postpones a fight for a nearby weapon. With plenty of ammunition
    or on an earlier level, the driver keeps its usual behavior."""
    field = Field()
    field.lay_ten()
    d, reads = field.unit(), field.reads
    d.later_sample(0.0, 100, reads, None, HERE, HERE)
    assert d.s["weapons_lying"] == [((3.0, 0.0, struct.unpack("<f", struct.pack("<f", 0.1))[0]), 100)] and d.calls == ["sample"], d.s
    assert len(d.said) == 1 and "5 weapons lie about: one with 60" in d.said[0], d.said
    assert not d.fight(0.0, 101, HERE, HERE) and d.calls == ["sample"], "it fought with nothing, a weapon 3.0 away"
    assert d.take(102, HERE, HERE) and not d.fight(0.0, 103, HERE, HERE), d.s
    fetch_until = 102 + 2 * arms.FIRST_TICKS
    assert not d.fight(0.0, fetch_until, HERE, HERE), "it stopped waiting for the weapon too soon"
    assert d.fight(0.0, fetch_until + 1, HERE, HERE), "it never fights again"
    # the one gone to is left out; then a full one behind a hole, over a way; then the farther one, for which no fight waits,
    # over a way too; none left; and later the first again
    field.lay_behind_hole()
    got, ways = [], []
    for tick in (500, 1200, 1850):
        d.s["take"] = None
        d.later_sample(0.0, tick, reads, None, HERE, HERE)
        d.calls[:] = []
        got.append((d.s["loose"] and round(d.s["loose"].place[0], 1), bool(d.s["weapons_lying"]), d.fight(0.0, tick + 1, HERE, HERE)))
        d.calls[:] = []
        # (a volume; a wait; a car that is away; and one in reach, and a step that says stand still)
        for goal, step, car in ((9001, 0, None), ("there", 0, None), ("car", 0, None), ("car", 0, 5), ("there", 1, None)):
            d.s["later_step"], d.s["car_since"] = {"there": (step, 0)}, car
            d.later_walk(0.0, tick + 2, reads, HERE, HERE, goal)
        ways.append(d.calls[:])
        d.later_walk(0.0, tick + 2 + arms.WAY_TICKS + 1, reads, HERE, HERE, 9001)     # (never come to: given up)
    assert got == [(2.5, False, False), (6.0, False, True), (None, False, True)], got
    assert [[c if isinstance(c, str) else round(c[1], 1) for c in w] for w in ways] == [
        [2.5] * 3 + ["walk"] * 2, [6.0] * 3 + ["walk"] * 2, ["walk"] * 5], ways
    d.s["take"] = None
    d.later_sample(0.0, 102 + arms.GO_AGAIN, reads, None, HERE, HERE)
    assert round(d.s["weapons_lying"][0][0][0], 1) == 3.0, d.s
    for more in ({"rounds": (40, 5)}, {"later": None}, {"take": {"t0": 1}}):
        e = field.unit(**more)
        e.later_sample(0.0, 100, reads, None, HERE, HERE)
        assert e.s["weapons_lying"] == [((1.0, 1.0, 0.0), 5)] and not e.said, (more, e.s)
    d.s["loose"] = None
    d.later_sample(0.0, 9000, {}, None, HERE, HERE)
    assert d.s["weapons_lying"] == [], "a list that is not read gives none"
    return "of 10 things that lie there the one with 60 left, then the full one behind a hole, then 90"


@check
def arms_after_a_set_back():
    """A weapon gone to a short while ago is left out. One gone to in the life before lies there again after the set back."""
    field = Field()
    field.lay(9, (3.0, 0.0, 0.1), spent=0.4, kind=CHARGE)
    handle, = (handle for handle, listed, *_ in field.unit().pool(field.reads) if listed)
    for went, found in ((90, False), (900, True)):
        d = field.unit(loose_went={handle: went})
        d.later_sample(0.0, 100, field.reads, None, HERE, HERE)
        assert bool(d.s["loose"]) == found, (went, d.s["loose"])


@check
def arms_given_up():
    """Check when the unit gives up walking straight to a weapon and when it skips a new choice.
    A rim can block the walk. The unit keeps trying while it gets closer or is within reach.
    With no ammunition, it skips new choices once it has chosen VAIN_MOST different weapons.
    A search with ammunition clears the record. Each choice expires after GO_AGAIN ticks."""
    field = Field()
    field.lay_ten()
    field.lay_behind_hole()
    g, kept = field.unit(), []
    g.take_own = {"t0": 100, "place": (4.0, 0.0, 0.0), "held": None}
    for tick, x in ((100, 0.0), (180, 1.0), (260, 1.1), (280, 1.1)):
        g.s["take"], g.s["weapons_lying"] = g.take_own, []
        kept.append(g.take(tick, (x, 0.0, 0.0), HERE))
    assert kept == [True, True, True, False] and "take" not in g.s and g.calls == ["+0 stick left 0 0"], (kept, g.calls)
    g.take_own = {"t0": 300, "place": (4.0, 0.0, 0.0), "held": None}
    for tick in (300, 300 + 2 * arms.NO_NEARER):
        g.s["take"] = g.take_own
        assert g.take(tick, (3.4, 0.0, 0.0), HERE), "beside it"
    v, went = field.unit(loose_tried=dict((n, 90) for n in range(arms.VAIN_MOST))), []
    for tick, left in ((100, 0), (100 + arms.LOOK_EVERY, 5), (100 + 2 * arms.LOOK_EVERY, 0)):
        v.s.update({"rounds": (left, 0), "take": None})
        v.later_sample(0.0, tick, field.reads, None, HERE, HERE)
        went.append(bool(v.s["loose"]))
    assert went == [False, True, True] and len(v.s["loose_tried"]) == 1, (went, v.s)


@check
def arms_choice():
    """Check which weapon the unit chooses and how it locates an enemy riding in a vehicle.
    The current choice gets a distance advantage of KEEP_CHOICE. The unit can climb farther
    than it can safely descend. A weapon must offer at least WORTH_MORE extra rounds.
    With 50 rounds available, 38 rounds in hand qualify and 39 do not.
    For a rider whose body is far from its recorded position, the driver uses the body's position."""
    two = [arms.Weapon(1, (2.0, 0.0, 0.0), 50), arms.Weapon(2, (-2.5, 0.0, 0.0), 50)]
    assert [arms.choice(two, (x, 0.0, 0.0), {}, 10, last).handle for x, last in (
        (0.0, None), (-0.5, 1), (-1.5, 1), (0.2, 2), (1.0, 2))] == [1, 1, 2, 2, 1]
    deep = [arms.Weapon(1, (2.0, 0.0, z), 50) for z in (-1.4, 1.4)]     # (up 1.4 is a way; out of a trench as deep there may be none)
    assert not arms.choice(deep[:1], HERE, {}, 10) and arms.choice(deep[1:], HERE, {}, 10)
    assert arms.choice(two, HERE, {}, 10, None, 38).handle == 1 and arms.choice(two, HERE, {}, 10, None, 39) is None, "for the same again"
    g = Field().unit(actors=[Actor(1, 137, 4, (2.0, 0.0, 4.0), 3, 2.0), Actor(2, 137, 4, (3.0, 0.0, 4.0), 3, 1.0)])
    g.middle_of_actor = lambda reads, a: {1: (2.0, 0.0, 6.4), 2: (3.0, 0.0, 4.2)}[a.record]
    assert arms.carried(g, {}) == [Actor(1, 137, 4, (2.0, 0.0, 6.4), 3, 2.0), g.s["actors"][1]], arms.carried(g, {})


@check
def arms_few_rounds():
    """Check when a unit with a few rounds left fetches another weapon.
    It switches to the weapon with fewer rounds before the pickup if necessary.
    Under fire it goes only for a nearby weapon. Once the pickup begins, it can postpone
    fighting for up to FIRST_TICKS ticks. It saves its remaining shots for close range."""
    field = Field()
    # None means no pickup begins. Otherwise switch to the poorer weapon first only if needed.
    for rounds, hit, x, expected_switch in (
            ((7, 4), False, 1.0, True), ((4, 7), False, 1.0, False), ((7, 4), True, 1.0, True),
            ((7, 4), True, 4.2, None), ((7, 4), False, 4.2, True), ((40, 4), False, 1.0, None)):
        c = field.unit(rounds=rounds, hit=hit, loose=arms.Weapon(9, (x, 0.0, 0.0), 85), weapons_lying=[], loose_went={})
        fights = [bool(c.fight(0.0, 99, HERE, HERE))]
        c.take(100, HERE, HERE)
        c.s["take"] = begun = c.s.get("took")
        fights += [bool(c.fight(0.0, tick, HERE, HERE)) for tick in (101, 101 + arms.FIRST_TICKS)]
        skipped = expected_switch is None
        assert (begun is None) == skipped, (rounds, hit, x, begun)
        if not skipped:
            assert begun["spare"] is expected_switch, (rounds, hit, x, begun)
        assert fights == [x > arms.FIRST_NEAR or skipped, skipped, True], (rounds, hit, x, fights)
        few = sum(rounds) <= arms.ROUNDS_FETCH
        assert (c.fought["fight_range"], c.fought.get("charge")) == ((arms.FEW_RANGE, 1) if few else (9.0, None)), (rounds, c.fought)
        assert c.o is Driver.o, "the rule outlived the fight's step"


def looked_and_walked(d, field, goal):
    """Has the unit look for weapons and then walk toward the goal. Only the calls of the walk stay in d.calls."""
    d.later_sample(0.0, 100, field.reads, None, HERE, HERE)
    d.calls[:] = []
    d.later_walk(0.0, 101, field.reads, HERE, HERE, goal)


@check
def arms_one_only():
    """With rounds in one weapon only, 60 or fewer, the unit fetches another while it has the peace for it: nobody near and
    no hit of late. A room full of enemies may lie ahead, and 38 rounds do not last there. The empty weapon goes into the
    hand first, for the button changes that one. A unit without a second weapon only takes the new one up."""
    field = Field()
    field.lay(3, (3.0, 0.0, 0.0), (15, 30))         # (nearer, but with next to nothing more in it than the unit has)
    field.lay(4, (8.0, 0.0, 0.0), (90, 30))
    for rounds, state, weapon_x in (((38, 0), {}, 8.0), ((38, None), {}, 8.0), ((38, 0), {"near": True}, None),
                                    ((38, 0), {"hit": True}, None), ((61, 0), {}, None), ((38, 5), {}, None),
                                    ((38, 0), {"later": None}, None)):
        d = field.unit(rounds=rounds, loose=None, **state)
        looked_and_walked(d, field, 9001)
        w = d.s["loose"]
        assert (w and round(w.place[0], 1)) == weapon_x and d.calls == [(("foe", w.handle), weapon_x) if weapon_x else "walk"], (
            rounds, state, w, d.calls)
        if weapon_x:
            d.take(110, (7.0, 0.0, 0.0), HERE)
            begun = d.s["took"]
            assert begun["place"][0] == weapon_x and begun["spare"] == (rounds[1] is not None) and not begun["few"], (rounds, begun)


@check
def arms_on_a_car():
    """On a car the unit fetches a weapon from the car's own deck, along the line that the car's middle goes, and none from
    beside it, however near. The place it goes to comes on with the car. On a ship, where no such line is known, it fetches
    none."""
    # each: the car's middle line as Driver.middle_line gives it (y stays, at 0.0), and the x of the weapon gone to
    for car_line, weapon_x in (((1, 0.0), 8.0), (None, None)):
        field = Field()
        field.lay(3, (0.5, 3.0, 0.0), (90, 30))
        field.lay(4, (8.0, 0.2, 0.0), (90, 30))
        # (step 1 of "there" is a "hold" in arms_worlds.py: the level keeps the unit on what carries it)
        d = field.unit(rounds=(0, 0), loose=None, weapons_lying=[], goal=1, later_step={"there": (1, 0)}, actors=[])
        d.goals, d.car_line = ("here", "there"), car_line
        d.later_sample(0.0, 100, field.reads, None, HERE, HERE)
        w = d.s["loose"]
        assert (w and w.place[0]) == weapon_x, (car_line, w)
        assert d.take(100, HERE, HERE) is bool(weapon_x), (car_line, d.s)
        if weapon_x:
            field.lay(4, (18.0, 0.2, 5.0), (90, 30))
            d.later_sample(0.0, 104, field.reads, None, (10.0, 0.0, 5.0), HERE)
            assert [round(v, 1) for v in d.s["take"]["place"]] == [18.0, 0.2, 5.0], d.s["take"]


@check
def arms_not_from_a_kept_place():
    """A keep step blocks a planned walk to a weapon, however little ammunition the unit has.
    At a goal in UNSEEN, a keep step counts as a stand instead."""
    field = Field()
    field.lay(4, (8.0, 0.0, 0.0), (90, 30))
    for step, goes in (("keep", False), ("stand", True)):
        d = field.unit(rounds=(0, 0), loose=None, goal=0, later_step={})
        d.goals, d.later_level = ("kept",), lambda: {"waits": {"kept": ((step, HERE, ("ticks", 9000)),)}}
        looked_and_walked(d, field, "kept")
        assert (d.calls != ["walk"]) == goes, (step, d.calls)


@check
def arms_changed_back():
    """Check when the unit changes its weapons a second time on the way to a new one. It has the poorer one in hand for the
    exchange, and a fight on the way can change back to the good one. Then it changes again before it reaches for the new
    one, but not while the button for that is held. For some ticks after each change the old weapon still reads as the one
    in hand: that is no reason for another change."""
    # each: the rounds read at three samples as (in hand, in the other), what the trip has besides, and whether "spare",
    # which asks for the change, is set after each sample. The rows: a fight has changed them back; the old weapon still
    # reads as the one in hand; there is no second weapon; the button is held already
    for rounds_read, trip_more, changes_again in ((((43, 0), (0, 43), (43, 0)), {}, [False, False, True]),
                                                  (((43, 0), (43, 0), (0, 43)), {}, [False] * 3),
                                                  (((43, None), (43, None), (43, None)), {}, [False] * 3),
                                                  (((0, 43), (0, 43), (43, 0)), {"held": 160}, [False] * 3)):
        d = Field().unit(weapons_lying=[])
        d.take_own = d.s["take"] = {"t0": 100, "place": (1.0, 0.0, 0.0), "held": None, "changed": 120, **trip_more}
        got = []
        for tick, rounds in zip((124, 164, 204), rounds_read):
            d.s["rounds"] = rounds
            d.take(tick, HERE, HERE)
            got.append(bool(d.s["take"].get("spare")))
        assert got == changes_again, (rounds_read, trip_more, got)


@check
def arms_stand_after_set_back():
    """Set back to one checkpoint for the second time the driver stands a while, by its own code. With a few rounds left the
    unit does not, once its shield is full."""
    for rounds, stands in (((40, 4), True), ((7, 4), False)):
        d = driver_with((Arms,), 3062, (50.0, 0.0, 0.0), rounds=rounds, later=112, facing=(1.0, 0.0, 0.0),
                        vitality=Vitality(30.0, 70.0, 1.0, 1.0), restored={"tick": 1000, "n": 2})
        table, before = d.parts.set_backs, d.parts.set_backs.STAND_MORE
        stood = [bool(d.restored(tick / 30.0, tick, HERE)) for tick in (1000, 1000 + before - 1)]
        assert stood == [stands] * 2 and not d.restored(0.0, 1000 + before, HERE), (rounds, stood)
        assert table.STAND_MORE == before > 0, "the rule outlived the step"


@check
def arms_kinds():
    """Check how the weapon definition determines the round count and the fraction of charge spent.
    A blade counts as having zero rounds and all its charge spent. A charged weapon uses only
    its charge reading because its round count is unreliable. The unit releases the trigger when it is dry."""
    field = Field()
    b, reads = field.unit(), field.reads
    assert b.trigger({}, 100, 0) == [(0, "up right-trigger")] and b.s["trigger"] is False, "pulled with nothing in it"
    b.s["rounds"] = (30, 0)
    assert b.trigger({}, 100, 0) == "own", "held back with rounds in it"
    count = dict(reads, kind0=BLADE, c0=80, s0=0.2, kind1=CHARGE, c1=42, s1=0.25, kind2=MAGAZINE, c2=12, s2=0.0)
    assert b.rounds_now(count) == [(0, 1.0), (0, 0.25), (12, 0.0), (None, None)], b.rounds_now(count)


@check
def arms_held_still():
    """Where a level's step holds the unit still it fires as far as it can, strikes only at arm's length, and does not go back
    along its trail. At a FIRM_FLOOR goal a "hold" counts as a "stand", at which the unit may walk to a weapon."""
    f = Fight()
    d = f.unit
    assert d.shield(0.0, 8990, HERE, HERE) is True, "it goes back anywhere else"
    f.go(8990)
    d.s["later_step"], d.s["trail"], d.s["retreat"] = {"there": (1, 0)}, [HERE], 8990
    d.s["trail_healed"], d.s["return"] = [True], [HERE]
    assert d.shield(0.0, 8995, HERE, HERE) is False and "trail" not in d.s and "retreat" not in d.s, "back, where all moves"
    assert "trail_healed" not in d.s and "return" not in d.s
    f.go(9000)
    d.s["rounds"] = (9, 0)
    f.go(9010)
    assert f.reach == [9.0, 2.2, arms.HELD_RANGE] and d.o["fight_range"] == 9.0, f.reach
    d.later_level = lambda: {"waits": {"there": (("hold", 1),), arms.FIRM_FLOOR[0]: (("hold", 1),)}}
    assert [arms.step_of(d, g) for g in ("there", arms.FIRM_FLOOR[0], 9001)] == ["hold", "stand", None]
