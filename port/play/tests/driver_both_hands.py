"""A weapon in each hand: when the unit takes a second one, and what the hands do with both."""
from driver import shooting, watches
from driver.enemies import Actor
from driver.objects import Make
from tests.common import AHEAD, NINTH_LEVEL_VOLUMES, ORIGIN, check, fighter
from tests.driver_weapons import CALM, RIGHT_SLOT_0, LyingAbout

HOLDS, PULLS = Make(True, False, None, True), Make(True, False, 11, True)       # fires on, and once a pull
BOTH_SLOTS_0_1 = 0x0100     # right hand in slot 0, left hand in slot 1
TWO_HANDED = Make(True, False, None, False)
FITS = (1.5, 0.0, 0.0), 0, 40, 0.0, 0                       # a weapon that lies about, as LyingAbout takes it
ENEMY = Actor(3, 60, 3, (1.0, 0.0, 0.0), 2, 2.0)


def with_hands(*weapons, **state):
    """A driver after looking at these weapons, what it sends and its log. By default it is unhurt with rounds."""
    d, sent, log = fighter([])
    there = LyingAbout(*weapons)
    d.memory = there.memory
    d.s.update(dict(CALM, hit_at=700, rounds=(60, 40), in_hand=HOLDS), **state)
    d.look_for_weapons(1000, there.reads)
    return d, sent, log


@check
def second_weapon_taken():
    """Unhurt, with rounds and with the left hand free, the unit goes to a weapon within 3 that fits that hand, and holds
    the button there."""
    d, sent, log = with_hands(FITS)
    assert d.take(1000, ORIGIN, AHEAD) and d.s["pending"]["target"] == (1.5, 0.0), d.s["pending"]
    assert "into the left hand" in "".join(log), log
    at = 1.4, 0.0, 0.0
    assert d.take(1100, at, AHEAD) and sent[-1] == "+0 press y-button 25t", sent[-2:]
    assert not any("x-button" in line for line in sent), sent
    d.s["left"] = HOLDS
    assert not d.take(1141, at, AHEAD) and "a weapon taken" in log[-1] and not d.s.get("take"), log[-1]


@check
def second_weapon_left_lying():
    """Check when the driver leaves a second weapon on the ground.
    It rejects a weapon that is too far away, needs both hands or has a different trigger interval.
    It also passes if the unit is hurt, has no rounds in the weapon in hand, needs both hands for its weapon,
    holds two weapons, is on deck or at a platform goal, or has an enemy nearby.
    On the later levels, winplay handles weapon searches."""
    far, both_hands, by_pulls = ((3.5, 0.0, 0.0),) + FITS[1:], FITS[:4] + (1,), FITS[:4] + (3,)
    for weapon, state in ((far, {}), (both_hands, {}), (by_pulls, {}), (FITS, {"in_hand": PULLS}),
                          (FITS, {"hit_at": 900}), (FITS, {"vitality": watches.Vitality(30.0, 70.0, 1.0, 0.4)}),
                          (FITS, {"rounds": (0, 40)}), (FITS, {"in_hand": TWO_HANDED}), (FITS, {"in_hand": None}),
                          (FITS, {"left": HOLDS}), (FITS, {"on_deck": 500, "bursting": -1}),
                          (FITS, {"later": NINTH_LEVEL_VOLUMES}),
                          (FITS, {"actors": [ENEMY._replace(place=(8.0, 0.0, 0.0))]})):
        d, sent, _ = with_hands(weapon, **state)
        assert not d.take(1000, ORIGIN, AHEAD) and "+0 press y-button 25t" not in sent, (weapon, state, sent)
    assert with_hands(by_pulls, in_hand=PULLS)[0].take(1000, ORIGIN, AHEAD), "two that are pulled"
    for tick, take in ((999, False), (1060, True), (1061, False)):
        d, _, _ = with_hands(FITS)
        assert bool(d.begin_take_left(tick, ORIGIN)) == take, tick


@check
def second_weapon_tried_once():
    """The button changes weapons where it takes none, so it is pressed once, and that weapon is left awhile."""
    d, sent, log = with_hands(FITS)
    at = 1.4, 0.0, 0.0
    for tick in (1000, 1050, 1100, 1150):
        d.take(tick, at, AHEAD)
    assert sum("y-button" in line for line in sent) == 1 and "no weapon taken" in log[-1], (sent, log)
    d.look_for_weapons(1200, LyingAbout(FITS).reads)
    assert not d.s["beside"] and not d.take(1200, at, AHEAD), d.s["beside"]


@check
def left_hand_is_read():
    """What the left hand holds, by the weapon's own definition, and a log entry when the hand gains or loses a weapon."""
    d, _, log = fighter([])
    there = LyingAbout()
    d.memory = there.memory
    for held, left, said in ((RIGHT_SLOT_0, None, None), (BOTH_SLOTS_0_1, HOLDS, "in the left hand too"),
                             (BOTH_SLOTS_0_1, HOLDS, None), (RIGHT_SLOT_0, None, "is empty again")):
        reads = dict(there.reads, **{watches.HELD: held})
        for i in range(2):
            reads.update(zip(watches.weapon_specs(i), (0xe1000003 + i, 40, 0.0)))
            reads.update(zip(watches.magazine_specs(i), (0xab0000, 1, 36)))
        del log[:]
        d.weapon_in_hand(1000, reads)
        assert d.s["left"] == left and d.s["rounds"] == ((80, None) if left else (40, 40)), (hex(held), d.s)
        told = [line for line in log if "left hand" in line]
        assert (not told if said is None else said in "".join(told)), (held, log)


def hold_two_weapons(make):
    """Give the driver matching weapons with rounds and return it and the commands it sends."""
    d, sent, _ = fighter([])
    d.s.update(in_hand=make, left=make, rounds=(60, 0))
    return d, sent


@check
def both_triggers():
    """While the left hand holds a weapon, the left trigger follows the right one. Dropping a pending release
    without a new right trigger command releases both. Losing the left weapon also calls for a release."""
    for make, first in ((HOLDS, [(0, "down right-trigger"), (15, "up right-trigger")]), (PULLS, None)):
        d, sent = hold_two_weapons(make)
        lines = d.trigger({}, 1000, 0)
        right, left = ([(at, line.split()[0]) for at, line in lines if side in line] for side in ("right-", "left-"))
        assert right == left and right and (not first or lines[:2] == first), lines
        d.s["left"] = None
        d.send(["+0 drop", "+0 stick left 0 0"])
        assert sent == ["+0 drop", "+0 up right-trigger", "+0 up left-trigger", "+0 stick left 0 0"], sent
        assert not d.let_go() and not any("left-" in line for _, line in d.trigger({}, 1100, 0)), "one weapon again"


@check
def left_weapon_lost_in_a_fight():
    """The left weapon falls while both triggers are held and the right one goes on firing. The next lines take back the
    ones that would let go of the left trigger, so they let go of it themselves, once."""
    for make in (HOLDS, PULLS):
        d, _ = hold_two_weapons(make)
        f = {}
        d.trigger(f, 1000, 0)
        d.s["left"] = None
        lines = [line for _, line in d.trigger(f, 1008, 0)]
        assert lines.count("up left-trigger") == 1 and "down left-trigger" not in lines, lines
        assert any("right-trigger" in line for line in lines), lines
        assert not any("left-trigger" in line for _, line in d.trigger(f, 1016, 0)), "once"


@check
def hands_that_are_full():
    """With two weapons the unit throws no grenade and strikes no blow while they have rounds: near by, it fires. Nor
    does it change them after many bursts. With both empty it strikes."""
    for left, rounds, presses in ((None, 60, "b-button"), (HOLDS, 60, "left-trigger"), (HOLDS, 0, "b-button")):
        d, _, _ = fighter([ENEMY])
        d.s.update(in_hand=HOLDS, left=left, rounds=(rounds, 0), grenades=(2, 0))
        lines = d.hands({"at_it": 0, "blows": 0, "bursts": 0}, 1000, ORIGIN, 1.0, ENEMY, on=True, clear=True, soon=0)
        assert any(presses in line for _, line in lines), (left, rounds, lines)
        d.s.update(rounds=(60, 40))
        d.s["actors"] = [ENEMY._replace(record=n, place=(5.0, 0.0, 0.0)) for n in (3, 4)]
        assert bool(d.throw({}, 2000, ORIGIN, 5.0, d.s["actors"][0])) == (not left), left
        assert bool(d.other_weapon({"at_it": shooting.SWAP_AFTER}, 2000)) == (not left), left
