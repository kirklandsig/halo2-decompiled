"""Check how the driver plays level 5 and boards the walking platform.

Start with fifth_level_ways for the routes before the platform. The next checks cover the start
of play, waits, shelter, running and weapons. Aboard simulates the platform for the checks
of the jump from the ledge, movement on deck and fights with the crew.
"""
import math
import struct

from driver import geometry, levels, objects, watches
from driver.enemies import Actor
from driver.levels import level3, level4, level5
from driver.levels.level5_platform import CALL_QUIET, CALLS, DECK_DOWN, DECK_FRONT, OFF_ROOF, QUIET, ROOF, SLOPE_HEAD
from driver.watches import Vitality
from tests.common import AHEAD, ORIGIN, a_driver, check, load_drive
from tests.driver_levels import at4, level_reads

CREW_SQUAD = 84
# An Actor is (record, squad, team, place, sight, left, rides). Team 3 is an enemy on this level.
# An actor with a sight above 0 sees the unit. left is its remaining body and shield combined.
# rides marks an actor whose unit has a parent, as at a mounted gun or in a vehicle. It defaults to False.
EXPLOSIVE, OTHER_GUN = 7, 5  # weapon handles
LEDGE = at4(*level5.LEDGE)
FRONT, IN_85, HEAD = DECK_FRONT[-1], DECK_DOWN[-1], SLOPE_HEAD[-1]


def world(place, count=level5.VOLUMES):
    return level_reads(at4(*place), count)


def on_level5(goal, **more):
    """A driver at a goal of the level."""
    d, _, _ = a_driver()
    d.begin_level(1.0, 4000, at4(960.0, 707.0, -18.5), goal, "a check")
    d.s.update(more)
    return d


def in_a_fight(at, *foes, **more):
    """Return a driver that has looked at these enemies once, and the state of its fight, empty if none began.
    The unit is on board if on_deck gives a tick, else before the jump."""
    d = on_level5("aboard5", team=1, vitality=Vitality(1, 1, 1.0, 1.0), actors=list(foes), **more)
    d.fight(1.0, 9000, at, AHEAD)
    return d, d.s.get("fight") or {}


class Aboard:
    """Simulates the platform in game memory for a driver past the last volume and records the routes the driver
    requests without walking them. The platform is the level's first machine type, facing a quarter turn left."""
    PLACE, BODY = (1070.0, 620.0, -22.0), (1074.5, 629.0, -11.5)
    POOL, TYPES, OBJECT, TYPE = 0x1000, 0x9000, 0x5000, 0xe1230045
    SLOT, ACTIVE, MACHINE, OTHER_KIND = 7, 1, 7, 6
    RECORD_SIZE, BODY_OFFSET_FIELD, BODY_OFFSET = 0x118, 0x116, 0x400
    FIRST_MACHINE_TYPE_OFFSET = 4
    FORWARD, LEFT, UP = (0.0, 1.0, 0.0), (-1.0, 0.0, 0.0), (0.0, 0.0, 1.0)

    def write_platform_entry(self, active, object_type):
        """Put the platform in its slot in an otherwise empty object pool."""
        pool = bytearray(objects.POOL_HEADER.size * watches.POOL_SIZE)
        slot = objects.POOL_HEADER.size * self.SLOT
        objects.POOL_HEADER.pack_into(pool, slot, 0xe001, active, object_type, 0, self.OBJECT)
        self.held[self.POOL] = bytes(pool)

    def __init__(self):
        # Keep each batch of commands together so the jump check can inspect the first push.
        self.sent, self.logs, self.asked, self.held = [], [], [], {}
        d = self.d = load_drive().Driver(self.sent.append, lambda: "", self.logs.append)
        d.begin_level(1.0, 9000, at4(*levels.WAYS[2066][-1]), "aboard5", "a check")
        d.s.update(level_seen_at=1.0, team=1)
        d.memory = lambda at, size: self.held.get(at, b"")[:size] or None
        d.hunt = lambda *_: self.asked.append("hunt")
        d.approach = self.approach
        d.look_at = lambda *_, **__: False
        self.reads = {watches.POOL: self.POOL, watches.MACHINE_TYPES: self.TYPES}
        record = bytearray(self.RECORD_SIZE)
        struct.pack_into("<I", record, 0, self.TYPE)
        struct.pack_into("<9f", record, objects.PLACE, *at4(*self.PLACE), *self.FORWARD, *self.UP)
        struct.pack_into("<h", record, self.BODY_OFFSET_FIELD, self.BODY_OFFSET)
        self.write_platform_entry(self.ACTIVE, self.MACHINE)
        self.held[self.TYPES + self.FIRST_MACHINE_TYPE_OFFSET] = struct.pack("<I", self.TYPE)
        self.held[self.OBJECT] = bytes(record)
        self.stands_at(self.BODY)
        self.sent.clear()

    def approach(self, goal, b, pos, fw, tick, seconds, ways):
        self.asked.append((goal, b, ways[goal]))
        return geometry.inside(pos, b)

    def stands_at(self, place):
        """The platform's body is there."""
        self.held[self.OBJECT + self.BODY_OFFSET] = struct.pack(
            "<13f", 1.0, *self.FORWARD, *self.LEFT, *self.UP, *at4(*place))

    def boarding_samples(self):
        """Yield each tick and the driver's boarding decision as the platform stands by the ledge."""
        for tick in (10000, 10060, 10119, 10180):
            self.d.platform(tick, self.reads, LEDGE)
            yield tick, self.d.cross_and_fight(100.0, tick, LEDGE, AHEAD)

    def jump(self):
        """Run all four samples to prepare for a check that starts after the jump."""
        for _ in self.boarding_samples():
            pass

    def on_board(self, **more):
        """Prepare the driver for a sample after the jump. Pass deck state here and the position to put."""
        self.jump()
        self.sent.clear()
        self.d.reset_walk = lambda: None
        self.d.s.update(actors=[], pending=None, trail=[LEDGE], trail_healed=[True], fight={"ended": 0}, hit_at=0)
        self.d.s.update(more)
        return self.d

    def put(self, seconds, tick, q):
        """Run one sample at platform coordinates q. Return whether the driver handles it and replace self.asked
        with the routes or hunts requested in this sample."""
        place = self.d.platform_to_world(q)
        self.d.deck(seconds, tick, place)
        self.asked.clear()
        return self.d.cross_and_fight(seconds, tick, place, AHEAD)

    def goes(self, name, way=None):
        """Check the last requested goal and, if way is given, the number of points in the route."""
        return bool(self.asked) and self.asked[-1][0] == name and (way is None or len(self.asked[-1][2]) == len(way))

    def by(self, way):
        """Checks the last requested route against way converted from the platform's frame to the start's frame,
        up to the end of the shorter route."""
        return all(math.dist(a, self.d.frame(self.d.platform_to_world(b))) < 1e-6 for a, b in zip(self.asked[-1][2], way))

    def foe(self, q, sight=3):
        """Return a crew member at platform coordinates q, with its position in world coordinates."""
        return Actor(3, CREW_SQUAD, 3, self.d.platform_to_world(q), sight, 1.0)

    def pressed(self, button):
        return sum(button in l for lines in self.sent for l in lines)


# ---- before the platform


@check
def no_grenade_from_behind_the_crates():
    """On the ledge a grenade is thrown at two enemies together from the rim only. From farther back it would come back from
    the crates before the unit."""
    d = Aboard().d
    for back, throws in ((0.0, True), (1.0, False)):
        here = at4(level5.LEDGE[0], level5.LEDGE[1] + back, level5.LEDGE[2])
        d.s["actors"] = [Actor(i, CREW_SQUAD, 3, (here[0] + i, here[1] - 5.0, here[2]), 3, 1.0) for i in range(2)]
        d.s.pop("threw", None)
        assert bool(d.throw({}, 10000, here, 5.0, d.s["actors"][0])) == throws, back


@check
def jump_past_a_friend():
    """A friend who stands before the ledge's rim sends the jump from there short, so the unit tries other spots along
    the rim. If none is clear, it chooses LEDGE. A friend at least 0.3 units behind the start or more than 0.45
    units from the jump path does not block it. An enemy is no friend."""
    w = Aboard()
    d, ledge = w.d, level5.LEDGE
    to = at4(ledge[0], ledge[1] - 4.0, ledge[2] - 1.4)

    def rim(*friends, team=1, west=0.0):
        """Return how far along x from LEDGE the place chosen for the jump lies, negative to the west.
        friends gives (x, y) offsets from LEDGE for units of that team. west is the unit's own offset along x,
        negative to the west too."""
        d.s["actors"] = [Actor(i, 78, team, at4(ledge[0] + x, ledge[1] + y, ledge[2]), 3, 1.0)
                         for i, (x, y) in enumerate(friends)]
        return round(d.free_rim(10410, at4(ledge[0] + west, *ledge[1:]), to)[0] - ledge[0], 1)
    assert rim() == rim((0.0, 0.8)) == rim((1.2, -0.2)) == rim((0.0, -0.2), team=3) == 0.0
    assert rim((0.0, -0.2)) == -0.5 and rim((0.0, -0.2), (-0.5, -0.2)) == -3.9
    assert rim((0.0, -0.2), west=-0.7) == -0.7 and rim((-0.7, -0.2), west=-0.7) == 0.0, "from where it stands"
    d.s["actors"] = [Actor(0, 78, 1, at4(ledge[0], ledge[1] - 0.2, ledge[2]), 3, 1.0)]
    w.jump()
    assert "across" not in "".join(w.logs) and d.s["pending"]["why"] == "rim", w.logs[-3:]
    # (the unit has moved less than 0.1, so the driver tries the next spot)
    d.platform(10400, w.reads, LEDGE)
    assert d.cross_and_fight(100.0, 10400, LEDGE, AHEAD) and rim((0.0, -0.2)) == -3.9, (d.s["rims_held"], w.logs[-3:])


@check
def fifth_level_ways():
    """Its volume goals are its own. Successive routes meet within 3 units horizontally."""
    goals = [g for g in level5.GOALS if isinstance(g, int)]
    assert level5.GOALS[-3:] == ("platform5", "aboard5", "end5") and len(set(goals)) == len(goals)
    assert not set(goals) & set(level3.GOALS + level4.GOALS)
    assert all(0 <= g - level5.THOUSAND < level5.VOLUMES and g in levels.WAYS and levels.DWELL[g] == 5 for g in goals)
    last = None
    for g in goals:
        way = levels.WAYS[g]
        assert last is None or geometry.flat(last, way[0]) < 3.0, (g, last, way[0])
        for a, b in zip(way, way[1:]):
            # (a slope, a step or a jump up, or the one drop into the yard)
            long, up = geometry.flat(a, b), b[2] - a[2]
            assert 0.2 < long < 30.0 and (abs(up) < 0.3 * long + 0.9 or -3.5 < up < 0.0 and long < 1.0), (g, a, b)
            assert len(b) == 3 or b[3] == "jump" and 0.5 < b[2] - a[2] < 1.2, (g, a, b)
        last = way[-1]
    # the hole in the road and the wall before it are gone round
    for g in (2009, 2011, 2010, 2012):
        for a, b in zip(levels.WAYS[g], levels.WAYS[g][1:]):
            for k in range(41):
                x, y = (a[i] + k / 40.0 * (b[i] - a[i]) for i in (0, 1))
                assert not (403.5 < x < 408.5 and y < 951.0) and not (384.5 < x < 388.5 and y < 950.3), (g, x, y)


@check
def fifth_level_begins():
    """Its play begins once its opening scene is over, whether the ticks begin again after that or go on."""
    for again in (True, False):
        d, _, logs = a_driver()
        d.s["level_seen_at"] = 1.0
        d.begin_level(1.0, 50000, at4(96.0, 953.0, -11.0), 1079, "a check")
        d.s.update(goal=len(level4.GOALS) - 1, passed=[(1065, 53009)])
        seconds = 4601.0
        d.sample(seconds, 53064, world((96.0, 953.0, -11.0), level4.VOLUMES))
        for tick in range(4, 2019, 60):
            seconds += 2.0
            d.sample(seconds, tick, world(level5.SCENE_PLACE + (-5.4,)))
            assert d.level != 5, (tick, logs)
        for tick in range(3, 100, 30) if again else range(2030, 2500, 60):
            seconds += 2.0
            d.sample(seconds, tick, world(level5.PLAY_START + (-5.43,)))
        assert d.level == 5 and d.goal == 2003 and "the fifth level's play begins" in "\n".join(logs), logs
        assert not d.board(4000, {}, ORIGIN, AHEAD) and not d.fetch(4000, {}, ORIGIN)       # (no vehicle is read)


@check
def fifth_level_opening_limit():
    """Check that both routes into the level wait through tick 2400 at the scene position when ticks advance."""
    pos = at4(*level5.SCENE_PLACE, -5.4)
    d, _, _ = a_driver(["resume=2003"])
    d.s.update(origin=level4.START, start_facing=0.0)
    for tick in (2400, 2401):
        reason = d.opening5(1.0, tick, level5.VOLUMES, pos, (level5.VOLUMES, tick - 1))
        d.begin_from_save(1.0, tick, tick - 1, level5.VOLUMES, {}, pos)
        assert bool(reason) == (d.level == 5) == (tick == 2401), (tick, reason, d.level)


@check
def fifth_level_from_the_list_or_a_save():
    """By the level list its opening scene comes first, whose end is no set back; from a kept save the play begins at
    the goal asked for."""
    d, _, logs = a_driver(["resume=2003"])
    samples = [(tick, level5.SCENE_PLACE + (-5.4,)) for tick in range(2, 400, 30)]
    samples += [(tick, level5.PLAY_START + (-5.43,)) for tick in range(2, 300, 30)]
    for k, (tick, place) in enumerate(samples):
        d.sample(1.0 + 2.0 * k, tick, world(place))
        assert d.level != 5 or place[0] > 167.0 and tick > 200, (tick, place, logs)
    assert d.level == 5 and not any("set back" in l for l in logs), logs
    for goal in (2003, 2020, 2033):
        d, _, logs = a_driver(["resume=%d" % goal])
        for i in range(5):
            d.sample(10.0 + i, 1000 + 30 * i, world((300.0, 950.0, 0.0)))
        assert d.level == 5 and d.goal == goal and "from a kept save" in "\n".join(logs), logs


@check
def waits_of_the_fifth_level():
    """Check the waits at two doors. Before volume 61 the unit waits for the deck's doors until global 33 is set, for
    6,000 ticks at most. Before volume 32 it waits for the hall's door until global 26 is set, for 9,000 ticks at most.
    It does not wait where the global is not read."""
    d = on_level5(2061, passed=[(2033, 7000)], globals={33: 0, 26: 0})
    assert "global 33 not set" in d.hold(2061, 7100) and d.hold(2105, 7100) is None
    for value, tick in ((1, 7200), (0, 13000), (None, 7100)):
        d.s["globals"][33] = value
        assert d.hold(2061, tick) is None and d.s.pop("hold_open") == 2061, (value, tick)
    assert "global 26 not set" in d.hold(2032, 7100)
    for value, tick in ((0, 16100), (1, 7100), (None, 7100)):
        d.s["globals"][26] = value
        assert d.hold(2032, tick) is None and d.s.pop("hold_open") == 2032, (value, tick)


@check
def shelter_of_the_fifth_level():
    """The wait before volume 32 is spent crouched in the niche's corner. The unit goes there again after a fight, with
    twelve pushes at most, and stands up for anything else."""
    d, pushes, sent = on_level5(2032), [], []
    d.send = sent.extend
    d.push = lambda pos, fw, target, *_, **__: pushes.append(d.frame(target)[:2])
    first, last = levels.SHELTER[2032]
    assert d.shelter(2032, 7100, at4(985.0, 711.6, -18.37), AHEAD) and geometry.flat(pushes[-1], first) < 0.01, pushes
    assert d.shelter(2032, 7140, at4(985.6, 713.4, -18.37), AHEAD) and geometry.flat(pushes[-1], last) < 0.01, pushes
    assert not sent and d.shelter(2032, 7160, at4(985.5, 715.1, -18.37), AHEAD) and pushes[-1] == pushes[-2], pushes
    for tick in (7180, 7186):
        assert not d.shelter(2032, tick, at4(985.4, 715.42, -18.37), AHEAD) and len(pushes) == 3, pushes
        d.stand_up(tick)
        assert sent == ["+0 down left-thumb"], sent
    d.stand_up(7192)
    assert sent[1:] == ["+0 up left-thumb"], sent
    moved = at4(984.0, 711.0, -18.37)
    assert not d.shelter(2032, 7300, moved, AHEAD)
    assert sum(d.shelter(2032, 7340 + 40 * i, moved, AHEAD) for i in range(15)) == 12 and len(pushes) == 3 + 12, pushes
    # (after twelve pushes the unit can still crouch within 0.8 of the corner)
    del sent[:]
    assert not d.shelter(2032, 7960, at4(985.6, 715.1, -18.37), AHEAD) and sent == ["+0 down left-thumb"], sent
    assert not d.shelter(2061, 7400, moved, AHEAD)


@check
def crew_let_pass_the_niche():
    """While waiting in the niche, the unit ignores the vehicle crew but can fight a nearby enemy on foot."""
    d, here = on_level5(2032), at4(985.4, 715.3, -18.37)
    d.s["team"] = 1
    for rides in (True, False):
        d.s["actors"] = [Actor(0, 60, 3, at4(987.0, 713.0, -18.37), 3, 1.0, rides)]
        foes, _, _ = d.fight_with(7186, here, {})
        assert bool(foes) != rides, (rides, foes)


@check
def run_down_to_the_yard():
    """Check when the unit runs to volume 23 and when it starts another run through the yard to volume 24.
    Marksmen overlook the route to volume 23. The unit runs even with ammunition, unless its shield is low.
    The first run ends at the yard, which has cover and a weapon. Here the unit runs again with both weapons dry.
    After three retreats it can also run with ammunition."""
    at, box = at4(825.6, 836.1, -14.5), geometry.level_box(at4(826.5, 783.0, -20.0), (6.0, 8.0, 4.0))
    for shield, begins in ((1.0, True), (0.4, False)):
        d = on_level5(2023, vitality=Vitality(1, 1, 1.0, shield), actors=[], rounds=(150, 150))
        assert bool(d.rush(1.0, 8000, at, 2023, box)) == begins, shield
    at, box = at4(*levels.WAYS[2023][-1]), geometry.level_box(at4(*levels.WAYS[2024][-1]), (3.0, 3.0, 3.0))
    for rounds, goes_on in (((150, 150), False), ((0, 0), True)):
        d = on_level5(2023, vitality=Vitality(1, 1, 1.0, 1.0), actors=[], rounds=rounds, rush=8000, passed=[])
        d.passed(1.0, 8200, at, "a check")
        assert d.goal == 2024 and d.on_last_stretch(at, 2024, box)
        assert bool(d.rush(1.1, 8210, at, 2024, box)) == goes_on, rounds


@check
def run_through_the_hall():
    """The hall before volume 29 is run with any shield for up to 1,800 ticks, and there is no way back for
    the shield's sake."""
    at = at4(960.0, 707.0, -18.5)
    box = geometry.level_box(at4(981.5, 708.0, -18.6), (7.0, 8.0, 2.2))
    for goal, shield, begins in ((2029, 0.2, True), (2031, 0.2, False)):
        d = on_level5(goal, vitality=Vitality(1, 1, 1.0, shield), actors=[])
        assert d.rush(1.0, 8000, at, goal, box) == begins, goal
        assert not begins or d.rush(1.0, 9700, at, goal, box) and not d.rush(1.0, 9801, at, goal, box)
        d.s.pop("rushed", None)
        d.s.update(trail=[at4(940.0 + i, 707.0, -18.5) for i in range(20)], trail_healed=[True] * 20)
        assert d.shield(1.0, 9900, at, AHEAD) != begins, goal


@check
def weapon_of_the_yard():
    """Check how the driver approaches the weapon in the yard.
    It chooses no route from the ledge above the weapon. Near the end of the ledge it goes around the end.
    On the weapon's floor it walks straight toward the weapon. It goes with many rounds left too, but normally
    skips the weapon for 3,000 ticks after starting a trip to it."""
    d = on_level5(2024, rounds=(250, 60), arms={})
    for at, first in (((821.3, 789.24, -19.46), None), ((807.5, 786.9, -18.8), (807.85, 786.25)),
                      ((812.0, 784.6, -20.0), (811.0, 785.2))):
        got = d.arms(7500, at4(*at), True)
        assert (got and geometry.flat(got[0], first) < 0.01) if first else got is None, (at, got)
    assert d.short() and d.arms(7500, at4(807.5, 786.9, -18.8)) and not d.arms(7600, at4(812.0, 784.6, -20.0))


@check
def weapon_that_bursts():
    """It is not fired at one that does not see the unit, nor before the view is on it, nor at arm's length."""
    for blast, off, sight, far, fires in (
            (None, 5.0, 2, 8.0, True), (EXPLOSIVE, 5.0, 2, 8.0, False), (EXPLOSIVE, 0.0, 2, 8.0, True),
            (EXPLOSIVE, 0.0, 0, 8.0, False), (None, 0.0, 0, 8.0, True), (EXPLOSIVE, 0.0, 2, 1.8, False)):
        d, sent, _ = a_driver()
        d.s.update(origin=ORIGIN, start_facing=0.0, team=1, vitality=Vitality(1, 1, 1, 0.9), goal=0, passed=[],
                   weapon=EXPLOSIVE, bursting=blast, rounds=(6, 0))
        d.look_held, d.now = [0.0, 0.0], 10.0
        d.aim = lambda f, a, pos, yaw, pitch: (0.1, 0.0, 0.05, (off, 0.0))
        foe = Actor(3, 49, 3, (far, 0.0, 0.0), sight, 1.0)
        d.aim_and_fire({"t0": 900, "pushes": 0, "bursts": 0, "at_it": 0, "blows": 0, "steps": 0, "dodges": 0,
                        "target": 3, "aim": {"more": (0.0, 0.0), "long": 0.05}}, 1000, ORIGIN, 0.0, 0.0, far, foe, [foe])
        assert any("down right-trigger" in line for line in sent) == fires, (blast, off, sight, far, sent)


# ---- onto the platform


@check
def stand_before_the_platform():
    """Past the last volume: to the passage and a stand there until global 18 is set, then to the ledge."""
    d, walked = on_level5("platform5", level_seen_at=1.0), []
    d.approach = lambda goal, b, *_: walked.append((goal, d.frame(geometry.center(b))[:2]))
    d.rest = lambda *_: walked.append("rest")
    for i, (place, set_, want) in enumerate((
            (levels.WAYS[2066][-1], 0, ("platform5", level5.PASSAGE)), (level5.PASSAGE, 0, "rest"),
            (level5.PASSAGE, 1, None), (level5.PASSAGE, 1, ("aboard5", level5.LEDGE)), (level5.LEDGE, 1, "rest"))):
        walked.clear()
        d.sample(20.0 + 2 * i, 9100 + 60 * i, dict(world(place), **{watches.global_spec(18): set_}))
        if want in (None, "rest"):
            assert walked[-1:] == ([] if want is None else [want]), (i, walked)
        else:
            assert walked[-1][0] == want[0] and geometry.flat(walked[-1][1], want[1]) < 0.1, (i, walked)


@check
def off_the_ledges_curb():
    """The ledge before the platform: off its east curb first, and on by the known way from there."""
    d, _, _ = a_driver()
    d.begin_level(1.0, 40000, (485.0, 11.0, -5.6), "aboard5", "a check")
    walked, pushes, push = [], [], d.push
    d.approach = lambda *a, **k: walked.append(a[0])
    d.push = lambda pos, fw, target, ticks, tick, why, **k: pushes.append((why, d.frame(target)[0])) or push(
        pos, fw, target, ticks, tick, why, **k)
    for x, tick, gone in ((1077.59, 40228, []), (1077.55, 40232, []), (1077.2, 40240, ["aboard5"])):
        d.stand_at("aboard5", level5.LEDGE, 1.0, tick, d.unframe((x, 641.16)) + (-5.6,), AHEAD)
        assert [why for why, _ in pushes] == ["curb"] and pushes[0][1] < 1077.1 and walked == gone, (x, pushes, walked)
    assert "pending" not in d.s
    curb = d.unframe((1077.59, 641.16)) + (-5.6,)
    for tick, count in ((40300, 2), (40309, 2), (40310, 3)):
        assert d.off_curb(tick, curb, AHEAD) and len(pushes) == count, (tick, pushes)


@check
def platform_is_found():
    """Check how the driver finds the platform in the object pool and tracks its body and time at rest.
    It reuses the last reading for less than 60 ticks and clears the position and body if the next read fails.
    The platform can be found without its body. Inactive entries and other object types do not count."""
    p = Aboard()
    d = p.d
    p.stands_at((1070.0, 620.0, -11.0))
    d.platform(9500, p.reads, level4.START)
    got = d.s["platform"]
    assert math.dist(d.frame(got["place"]), p.PLACE) < 0.01 and got["body"].forward[1] == 1.0, got
    d.platform(9530, {}, level4.START)
    assert "facing 90 degrees" in p.logs[-1] and d.s["platform"] is got, p.logs
    assert math.dist(d.frame(d.platform_to_world((2.0, 1.0, 3.0))), (1069.0, 622.0, -8.0)) < 0.01
    d.platform(9560, p.reads, level4.START)
    assert d.s["platform"]["still"] == 9500
    d.platform(10700, {}, level4.START)
    assert d.s["platform"]["place"] is None and d.platform_to_world(ORIGIN) is None
    assert not d.cross_and_fight(107.0, 10700, LEDGE, AHEAD)
    del p.held[p.OBJECT + p.BODY_OFFSET]
    assert d.find_platform(p.reads) == (got["place"], None)
    for active, object_type in ((0, p.MACHINE), (p.ACTIVE, p.OTHER_KIND)):
        p.write_platform_entry(active, object_type)
        assert d.find_platform(p.reads) is None


@check
def jump_onto_the_platform():
    """The unit jumps from the ledge's rim once the platform has stood for 120 ticks. It does not jump from too far.
    From farther back on the ledge it first goes to the rim, slowly and with no jump."""
    p = Aboard()
    d = p.d
    for tick, aboard in p.boarding_samples():
        assert aboard == (tick == 10180) == bool(p.sent), (tick, p.sent)
    assert any("a-button" in l for l in p.sent[0]) and "across to the platform" in p.logs[-1], (p.sent, p.logs[-1])
    x, y = (float(v) for v in p.sent[0][0].split()[3:])
    assert abs(x) < 0.45 and y > 0.0 or x > 0.9, p.sent[0]              # (the platform is to the unit's right: south)
    assert d.cross_and_fight(101.0, 10190, LEDGE, AHEAD) and len(p.sent) == 1    # (the push goes on to its end)
    retry = 10180 + d.s["pending"]["n"] + 40
    assert d.cross_and_fight(101.1, retry - 1, LEDGE, AHEAD) and len(p.sent) == 1
    assert d.cross_and_fight(101.2, retry, LEDGE, AHEAD) and len(p.sent) == 2
    assert not d.cross_and_fight(102.0, 10400, (LEDGE[0] - 30.0,) + LEDGE[1:], AHEAD)
    for aside, back, to in ((0.0, 1.45, (0.0, 0.0)), (-0.6, 0.9, (0.0, 1.1)), (0.2, 0.2, None)):
        d.s.pop("pending", None)
        p.sent.clear()
        assert d.cross_and_fight(102.5, 10400, (LEDGE[0] + aside, LEDGE[1] + back, LEDGE[2]), AHEAD), (aside, back)
        assert bool(p.pressed("a-button")) == (to is None), (aside, back, p.sent)
        if to:
            assert math.hypot(*(float(v) for v in p.sent[0][0].split()[3:])) < 0.6, p.sent
            assert geometry.flat(d.s["pending"]["target"], (LEDGE[0] + to[0], LEDGE[1] + to[1])) < 0.01, d.s["pending"]


@check
def jump_waits_for_the_crew():
    """An enemy on the upper floor can delay the jump. An enemy below does not. Once the upper floor clears,
    the driver waits 150 ticks from the last sighting in this test."""
    p = Aboard()
    d = p.d
    p.jump()

    def jumps(tick):
        d.s.pop("pending", None)
        p.sent.clear()
        assert d.cross_and_fight(102.6, tick, LEDGE, AHEAD), tick
        return bool(p.pressed("a-button"))
    for q, held in (((2.0, 0.5, 3.0), True), ((2.0, 0.5, 1.2), False)):
        d.s.update(actors=[p.foe(q)], rim5=None)
        assert jumps(10400) != held, (q, p.sent)
    # The crew list extends farther forward. Only the jump check includes a reading of zero strength.
    d.s.update(actors=[p.foe((6.75, 0.0, 3.0))], rim5=None)
    assert d.crew(2.3, 4.6) and jumps(10500)
    d.s.update(actors=[p.foe((6.5, 0.0, 3.0))._replace(left=0.0)], rim5=None)
    assert not d.crew(2.3, 4.6) and not jumps(10600)
    d.s.update(rim5=None)
    for tick, up, held in ((11000, True, True), (11060, True, True), (11120, False, True), (11240, False, False)):
        d.s["actors"] = [p.foe((2.0, 0.5, 3.0))] if up else []
        assert jumps(tick) != held, (tick, p.sent)


# ---- on board


@check
def stands_on_board():
    """On board the unit goes to the front and stands there, goes down to volume 85, comes up for another stand and
    then hunts those that are left. After a fight the stand begins again."""
    p = Aboard()
    d = p.on_board()
    assert p.put(103.0, 12000, (0.8, 1.6, 3.0)) and p.goes("front5") and p.by(DECK_FRONT), p.asked
    assert d.s["on_deck"] == 12000 and not d.s["trail"]
    assert p.put(103.5, 12100, FRONT) and not p.asked and d.s["fronts"] == 1
    assert p.put(104.0, 12100 + QUIET - 60, FRONT) and not p.asked
    d.s["fight"]["ended"] = 12500                                       # (a fight: the stand begins again)
    assert d.last_fight_tick(12499) == 0 and d.last_fight_tick(12500) == 12500
    assert p.put(104.1, 12100 + QUIET + 60, FRONT) and not p.asked
    assert p.put(104.2, 12500 + QUIET, FRONT) and p.goes("deck5") and p.by(DECK_DOWN), p.asked
    assert p.put(105.0, 13500, IN_85) and d.s["lower_visit_at"] == 13500
    assert p.put(105.1, 13510, IN_85) and p.goes("front5", DECK_DOWN), p.asked
    assert p.put(105.5, 13700, FRONT) and not p.asked and d.s["fronts"] == 2
    assert p.put(105.6, 13700 + QUIET - 10, FRONT) and not p.asked
    assert p.put(106.0, 13700 + QUIET, FRONT) and p.asked == ["hunt"], p.asked
    d.deck(106.05, 14640, d.platform_to_world((-2.4, 0.0, 4.1)))              # (its roof is a part of it)
    assert d.s["on_deck"] == 12000
    x, y, z = d.platform_to_world(IN_85)
    d.deck(106.5, 14800, (x, y - 9.0, z - 8.0))
    assert d.s["on_deck"] is None and "off the platform again" in p.logs[-1], p.logs[-2:]


@check
def crew_called_up():
    """Lure the crew upstairs with two grenades on the first call, or a shot if there are no grenades.
    Return to the front when spotted. A fight resets the count of unanswered calls. After CALLS unanswered
    calls and a quiet wait, go down to volume 85."""
    p = Aboard()
    below = (-3.1, 1.2, 1.2)
    d = p.on_board(on_deck=20000, lower_visit_at=None, fronts=1, fronts_due=1, front_at=20000, grenades=(2, 1))
    d.s["actors"] = [p.foe(below, 0)]
    d.look_to = lambda *_: False
    assert p.put(107.0, 20000 + CALL_QUIET - 10, FRONT) and not p.asked
    assert p.put(107.1, 20000 + CALL_QUIET, FRONT) and p.goes("call5", SLOPE_HEAD), p.asked
    p.sent.clear()
    for seconds, tick, thrown in ((107.2, 20400, 1), (107.3, 20440, 1), (107.4, 20480, 2)):
        assert p.put(seconds, tick, HEAD) and p.pressed("left-trigger") == thrown == d.s["call"]["call_tries"], p.sent
    assert p.put(107.5, 20500, HEAD) and d.s["call"] and p.put(107.6, 20530, HEAD) and not d.s["call"]
    assert (d.s["fronts_due"], d.s["calls"]) == (2, 1)
    assert d.s["last_call_at"] == 20530
    assert p.put(107.7, 20540, HEAD) and p.goes("front5") and p.put(107.8, 20700, FRONT) and d.s["fronts"] == 2
    p.sent.clear()
    d.s["grenades"] = (0, 0)
    assert p.put(108.0, 21000, FRONT) and p.goes("call5") and p.put(108.1, 21100, HEAD), p.asked
    assert not p.pressed("left-trigger") and p.pressed("right-trigger"), p.sent
    d.s["actors"] = [p.foe(below)]
    assert d.lure(21110, d.platform_to_world(HEAD)) and not d.s["call"] and d.s["fronts_due"] == 3
    assert (d.s["last_call_at"], d.s["calls"]) == (21110, 1)
    assert d.lure(21200, d.platform_to_world(HEAD)) and p.put(108.2, 21210, FRONT) and d.s["fronts"] == 3
    d.s["fight"]["ended"] = 21300                                       # (they came: that call counts for nothing)
    assert p.put(108.3, 21600, FRONT) and p.goes("call5") and d.s["calls"] == 0, d.s["calls"]
    d.s["calls"] = CALLS
    assert p.put(108.4, 21610, FRONT) and not p.asked
    assert p.put(108.5, 21300 + QUIET, FRONT) and p.goes("deck5"), p.asked
    d.s["actors"] = []
    assert p.put(108.6, 23000, FRONT) and p.goes("deck5")               # (nobody there, the quiet wait over)
    # A hit interrupts a call. Keep its start tick so the next call can see the hit and reset the count.
    d.s.update(call={"tick": 23100}, hit_at=23101)
    assert p.put(108.7, 23102, HEAD) and p.goes("front5")
    assert d.s["call"] is None and (d.s["last_call_at"], d.s["calls"], d.s["fronts_due"]) == (23100, CALLS, 4)


@check
def one_attempt_down_the_slope():
    """Stop after one shot without grenades, after the last grenade, or after one grenade on a later call."""
    for held, last, button in ((0, None, "right-trigger"), (1, None, "left-trigger"), (3, 20000, "left-trigger")):
        p = Aboard()
        d = p.on_board(on_deck=20000, fronts=1, fronts_due=1, grenades=(held, 0), last_call_at=last)
        d.look_to = lambda *_: False
        d.call_up(110.0, 21000, d.platform_to_world(HEAD), AHEAD)
        assert p.pressed(button) == 1
        d.s["grenades"] = (max(0, held - 1), 0)
        d.call_up(113.0, 21080, d.platform_to_world(HEAD), AHEAD)
        assert d.s["call"] is None and p.pressed("left-trigger") + p.pressed("right-trigger") == 1


@check
def refuge_on_the_roof():
    """After a hit on the upper floor, a low shield sends the unit to the roof by the less crowded lane.
    Allow 500 ticks to reach the roof. Leave by the front edge when healed after at least 150 quiet ticks."""
    p = Aboard()
    d = p.on_board(on_deck=20000, front_at=20000, fronts=1, fronts_due=1)
    front, roof = d.platform_to_world(FRONT), d.platform_to_world(ROOF[-1])

    def hurt(shield, tick):
        d.s.update(vitality=Vitality(1, 1, 1.0, shield), hit_at=tick)
    # With equal numbers on both sides, stay on the current side. The center counts as left.
    hurt(0.3, 23990)
    for y, side in ((-1.0, -1), (0.0, 1), (1.0, 1)):
        d.s.update(roof5=None, roofed=None, actors=[])
        assert d.refuge(109.0, 24000, d.platform_to_world((1.0, y, 3.0)))
        assert d.s["roof5"]["side"] == side, y
    d.s["actors"] = [p.foe((1.0, 1.5, 3.0))]
    for shield, hit, at, goes in ((0.6, 23990, FRONT, False), (0.3, 23000, FRONT, False),
                                  (0.3, 23990, (-2.6, 0.0, 2.0), False), (0.3, 23990, FRONT, True)):
        hurt(shield, hit)
        d.s.update(roof5=None, roofed=None)
        assert d.refuge(109.0, 24000, d.platform_to_world(at)) == goes, (shield, hit, at)
    assert d.s["roof5"]["side"] == -1 and not d.lure(24001, d.platform_to_world((-2.6, 0.0, 2.04)))
    assert p.put(109.1, 24010, FRONT) and p.goes("roof5") and d.refuge(109.1, 24010, front)
    assert math.dist(p.asked[-1][2][1], d.frame(d.platform_to_world((0.8, -1.6, 2.96)))) < 1e-6, p.asked[-1]
    assert p.put(109.2, 24200, ROOF[-1]) and d.s["roof5"]["there"] == 24200 and not d.refuge(109.3, 24210, roof)
    assert p.put(109.4, 24500, ROOF[-1]) and not p.asked                # (not full yet: it stays)
    hurt(1.0, 23990)
    assert p.put(109.5, 24510, ROOF[-1]) and p.goes("front5", OFF_ROOF), p.asked
    hurt(0.2, 24580)
    assert not d.refuge(109.6, 24590, front) and not d.refuge(109.7, 24700, front)
    hurt(0.2, 24790)
    assert d.refuge(109.8, 24800, front) and not d.refuge(109.9, 25301, front) and d.s["roof5"] is None


@check
def seen_on_the_way_down():
    """A nearby enemy that sees the unit on its way down can send it back to the front for one more stand.
    It begins no fight on the way for up to 360 ticks. A return can raise fronts_due from 40 to 41, no higher."""
    p = Aboard()
    d = p.on_board(on_deck=12000, lower_visit_at=13500, fronts=2, fronts_due=2)
    down = d.platform_to_world((-2.6, 0.0, 2.04))
    assert not d.lure(14650, down)
    d.s["actors"] = [p.foe((-4.0, 0.5, 1.2))]
    assert not d.lure(14655, d.platform_to_world((2.0, 0.0, 2.96)))
    assert d.lure(14660, down) and d.s["fronts_due"] == 3 and d.lure(14700, down)
    assert d.cross_and_fight(106.1, 14700, down, AHEAD) and p.goes("front5", DECK_DOWN), p.asked
    assert not d.lure(15100, down) and p.put(106.2, 15110, FRONT) and d.s["fronts"] == 3 and d.s["lured"] is None
    d.s["fronts_due"] = 40
    assert d.lure(15120, down) and d.s["fronts_due"] == 41
    assert p.put(106.3, 15130, FRONT) and not d.lure(15140, down)


# ---- the fight there


@check
def crew_that_is_fought():
    """On board, fight enemies on the same floor, only within 2.2 units when out of ammunition.
    From the ledge, target enemies upstairs even when they cannot see the unit. A nearly beaten enemy can
    take priority if it is at most 2.5 units farther away than the first candidate. Enemies that see the unit
    can come first even when another enemy is nearer."""
    for on, up, rounds, far, fights in ((1, -1.8, (8, 144), 3.0, False), (1, 0.0, (8, 144), 3.0, True),
                                        (None, -1.7, (8, 144), 6.0, True), (None, -3.7, (8, 144), 5.0, False),
                                        (1, 0.0, (0, 0), 3.0, False), (1, 0.0, (0, 0), 1.4, True)):
        _, fight = in_a_fight(ORIGIN, Actor(3, CREW_SQUAD, 3, (far, 0.0, up), 3, 1.0), on_deck=on, rounds=rounds)
        assert bool(fight.get("on")) == fights, (on, up, rounds, far)

    def foe(n, far, left):
        return Actor(n, CREW_SQUAD, 3, (LEDGE[0] + far, LEDGE[1], LEDGE[2] - 1.8), 0, left)
    for foes, target in (((foe(3, 5.0, 2.0), foe(4, 7.0, 0.5)), 4), ((foe(3, 5.0, 2.0), foe(4, 7.2, 1.5)), 3),
                         ((foe(3, 4.0, 2.0), foe(4, 7.0, 0.5)), 3), ((foe(3, 7.0, 2.0),), 3)):
        d, fight = in_a_fight(LEDGE, *foes, on_deck=None, rounds=(144, 8))
        assert fight.get("target") == target, (foes, fight)
        assert d.ambush(LEDGE) and not d.ambush((LEDGE[0], LEDGE[1] + 8.0, LEDGE[2]))


@check
def steps_end_on_the_floor():
    """On board, check the step's endpoint against the deck or roof even if the trail goes farther.
    On the ledge, a 1.15-unit dodge needs 0.5 more clearance from the rim than a 0.6-unit step."""
    p = Aboard()
    d = p.on_board(on_deck=9000)
    for q, way, good in (((4.5, 0.0, 3.0), 1.0, False), ((4.5, 0.0, 3.0), -1.0, True), ((2.0, 0.0, 3.0), 1.0, True),
                         ((-1.2, 0.0, 2.9), -1.0, False), ((-2.4, 0.0, 4.3), 1.0, True), ((2.0, 0.0, 4.9), 1.0, False)):
        a, b = d.platform_to_world(q), d.platform_to_world((q[0] + way, q[1], q[2]))
        d.s["trail"] = [a, b]
        assert d.footing(a, geometry.heading(a, b)) == good, (q, way)
    d.s["on_deck"] = None
    for way, good in ((0.0, False), (90.0, True), (180.0, True), (-90.0, False)):
        assert d.footing(LEDGE, math.radians(way)) == good, way
    back = (LEDGE[0] - 0.5, LEDGE[1] + 1.1, LEDGE[2])
    for at, way, good in ((LEDGE, 180.0, False), (back, 180.0, True), (back, 0.0, False), (back, -90.0, False),
                          (back, 90.0, True)):
        assert d.footing(at, math.radians(way), 1.15) == good, (at, way)


@check
def bursting_weapon_on_board():
    """Checks that on board the driver requests a switch away from an explosive weapon if the other has rounds
    and enough time has passed since the last switch. Repeated bursts do not make it request a switch back.
    It also keeps grenades for enemies farther away than it does off the platform."""
    d = on_level5("aboard5", team=1, actors=[])
    for on, weapon, rounds, tick, changes in (
            (9000, EXPLOSIVE, (8, 144), 9100, True), (9000, EXPLOSIVE, (8, 144), 9130, False),
            (9000, EXPLOSIVE, (8, 144), 9170, True), (None, EXPLOSIVE, (8, 144), 9300, False),
            (9000, OTHER_GUN, (144, 8), 9400, False), (9000, EXPLOSIVE, (8, 0), 9500, False)):
        d.s.update(on_deck=on, weapon=weapon, bursting=EXPLOSIVE, rounds=rounds)
        assert (d.other_weapon({"at_it": 0}, tick) is not None) == changes, (on, weapon, rounds, tick)
    strong = Actor(3, CREW_SQUAD, 3, (3.3, 0.0, 0.0), 3, 2.0)
    d.s.update(weapon=OTHER_GUN, bursting=EXPLOSIVE, rounds=(144, 8))
    for on in (9000, None):
        d.s["on_deck"] = on
        assert bool(d.other_weapon({"at_it": 99}, 9600)) == bool(d.throw({}, 9600, ORIGIN, 3.3, strong)) == (on is None)


@check
def those_left_alone_are_enemies_again():
    """Reconsider skipped enemies after 300 idle ticks. A gap of more than 60 ticks between checks
    restarts the count."""
    d = on_level5("aboard5")
    d.s["left_alone"] = {3: (3.0, 0.0, 0.0)}
    for tick in range(9000, 9301, 30):
        assert "left_alone" in d.s, tick
        d.forget_spent(tick)
    assert "left_alone" not in d.s
    d.s["left_alone"] = {3: (3.0, 0.0, 0.0)}
    for tick in (9400, 9460, 9600, 9700, 9760):
        d.forget_spent(tick)
    assert "left_alone" in d.s


@check
def straight_down_to_the_deck():
    """Directly over the landing, there is no horizontal push to mark as a jump."""
    d = on_level5("aboard5")
    body = geometry.Axes(AHEAD, (0., 1., 0.), (0., 0., 1.), (*LEDGE[:2], LEDGE[2] - 4.))
    d.s.update(platform={"still": 10, "body": body})
    d.deck(10, 200, LEDGE)
    assert d.cross_and_fight(10, 200, LEDGE, AHEAD)
    assert not d.s.get("pending")


@check
def grenade_samples():
    """No extra look between the first throw and the second should end the call."""
    from tests.common import sample_orders
    from driver.levels.level5_platform import CALL_INTERVAL, RETURN_DELAY

    def replay(gaps):
        p = Aboard()
        d = p.on_board(on_deck=20000, fronts=1, fronts_due=1, grenades=(2, 1))
        d.look_to = lambda *_: False
        tick, second = 21000, None
        for gap in (0,) + gaps:
            tick += gap
            d.call_up(tick / 30., tick, d.platform_to_world(HEAD), AHEAD)
            if second is None and tick >= 21000 + CALL_INTERVAL:
                second = tick
            assert p.pressed("left-trigger") == (1 if second is None else 2)
            if second is not None and tick >= second + RETURN_DELAY:
                assert not d.s["call"]
                return None
            assert d.s["call"], "returned early"
        return tick, second
    sample_orders((4, 40, 48, 75), 4, replay)
