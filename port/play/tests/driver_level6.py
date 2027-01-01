"""Check how the driver plays level 6, from the opening scenes to the landing.

Start with sixth_level_ways for the routes. The next checks cover teams, the starting blade
and narrow floors. Waits, from common.py, holds a driver at a goal, and the checks give it the readings
of the doors, the lift and the rooms. Flight simulates the trip out.
The final checks cover vehicle assignments and the landing.
"""
import math
import struct
import types

from driver import geometry, levels, objects, other_player, shared_campaign, watches
from driver.enemies import Actor
from driver.levels import level3, level4, level5, level6
from driver.watches import Vitality
from tests.common import AHEAD, ORIGIN, Waits, a_driver, check, facing
from tests.driver_levels import level_reads
from tests.driver_weapons import RIGHT_SLOT_0

ON_LIFT, AT_PANEL = (122.9, 0.1, 64.5), (147.7, 5.9, 40.8)
# Device numbers in the level script.
LOCK_ENTRANCE, LOCK_EXIT = 228, 229
LIFT, GREAT_MACHINE, ARENA_EXIT = 222, 242, 238
SOUTH_GALLERY_DOOR, NORTH_GALLERY_DOOR = 215, 221


@check
def sixth_level_ways():
    """Its goals are its own, and each known way comes near the end of the one before it."""
    goals = [g for g in level6.GOALS if isinstance(g, int)]
    assert level6.GOALS[-1] == "end6" and len(set(level6.GOALS)) == len(level6.GOALS)
    assert not set(goals) & set(level3.GOALS + level4.GOALS + level5.GOALS)
    assert all(0 <= g - level6.THOUSAND < level6.VOLUMES and levels.DWELL[g] == 5 for g in goals)
    ways = level6.WORLD_WAYS
    assert ways[3009][-3:] == ways[3010][3:6]
    assert ways[3010][-5:] == ways[3011][:5] and ways[3011][2][-1] == "jump"
    assert ways[3012][-5:] == ways[3013][:5]
    assert ways[3014][-3:] == ways["lift6"] and ways["lift6"][1:] == ways["west6"][:2]
    assert ways["west6"][-5:] == ways["ride6"][:-1] and ways["ride6"][-2:] == [level6.LIFT_WEST, level6.LIFT]
    assert ways["panel6"][-5:] == ways[3047][4::-1]
    assert levels.ARMS[3025] == (
        (((131.9, -3.7, 38.43), (143.16, -5.89, 38.43)), (126.0, 146.0, -9.0, -3.4)),
        (((130.0, 0.1, 38.5), (132.0, 0.1, 39.23), (132.91, 0.93, 39.41)), (126.0, 150.0, -3.0, 3.0)))
    assert levels.ARMS["lift6"] == ((((126.3, 0.1, 62.93), (127.37, 2.2, 62.93)), (120.0, 131.0, -4.5, 4.6)),)
    last = None
    for g in level6.GOALS:
        way = levels.WAYS.get(g)
        if way is None:
            assert g in ("arena6", "fly6", "end6"), g
            last = level6.FLIGHT[-1] if g == "fly6" else last
            continue
        assert last is None or min(geometry.flat(last, q) for q in way) < 5.5, (g, last, way)
        for a, b in zip(way, way[1:]):
            long, up = geometry.flat(a, b), b[2] - a[2]
            sloped = abs(up) < 0.45 * long + 0.2 or -2.5 < up < 0.0 and long < 1.0
            assert 0.2 < long < 15.0 and (sloped or len(b) == 4 and 0.5 < up < 1.0), (g, a, b)
        last = way[-1]


@check
def sixth_level_begins():
    """With skipping enabled the driver can press A from tick 60 in the opening scenes. Play can begin near
    the start from tick 10, after the fifth level or from the level list. It takes no vehicle there."""
    for from_fifth in (True, False):
        d, sent, logs = a_driver([] if from_fifth else ["resume=3003"])
        d.s["level_seen_at"], seconds = 1.0, 5000.0
        if from_fifth:
            d.begin_level(1.0, 50000, (490.0, 1.7, -7.5), 2066, "a check")
            d.s.update(goal=len(level5.GOALS) - 1, passed=[("aboard5", 49490)])
            d.sample(seconds, 49500, level_reads((476.0, -34.0, -5.6), level5.VOLUMES))
        for tick in range(0, 1000, 60):                 # (a scene, the unit about 146 away on the flat)
            seconds += 2.0
            d.sample(seconds, tick, level_reads((-23.7, -0.4, -56.2), level6.VOLUMES))
            assert d.level != 6, logs
        assert 5 <= sum("a-button" in l for l in sent) <= 7, sent
        for tick in (7, 12, 40):
            seconds += 2.0
            d.sample(seconds, tick, level_reads(level6.PLAY_START + (75.0,), level6.VOLUMES))
        assert d.level == 6 and d.goal == 3003 and "the sixth level's play begins" in "\n".join(logs), logs
        assert not d.board(4000, {}, ORIGIN, AHEAD) and not d.fetch(4000, {}, ORIGIN)


@check
def friends_of_the_sixth_level():
    """For a unit on team 1, team 3 are friends here and enemies in levels 3 through 5."""
    d = Waits(3003).d
    for level, enemies in ((6, [False, True, False, True]), (5, [False, False, True, True])):
        d.s["level"] = level
        assert [d.enemy(team) for team in (1, 2, 3, 6)] == enemies, level


# ---- the blade


@check
def blade_has_no_rounds():
    """Of two weapons with a charge, the one that is the blade counts as empty."""
    reads = {watches.HELD: RIGHT_SLOT_0}
    for i, handle in enumerate((0x30001, 0x40002)):
        reads.update(zip(watches.weapon_specs(i), (handle, 0, struct.pack("<f", 0.1 * i))))
        reads.update(zip(watches.magazine_specs(i), (7 + i, 0, 0)))
    assert [watches.rounds(reads, *blade) for blade in ((), (0x30001,), (0x40002,))] == [(100, 90), (0, 90), (100, 0)]


# ---- its floors and its waits


@check
def steps_on_narrow_floors():
    """A fight's side steps go along the narrow floors, not over their edges, and are free elsewhere."""
    d, north, east = Waits(3003).d, math.pi / 2, 0.0
    for place, way, good in (((125.0, 6.0, 69.4), north, False), ((125.0, 6.0, 69.4), -north, False),
                             ((125.0, 6.0, 69.4), east, True), ((125.0, 5.4, 69.4), north, True),
                             ((140.3, 3.0, 64.5), east, False), ((140.3, 3.0, 64.5), north, True),
                             ((138.0, 1.2, 64.0), -north, False), ((138.0, 1.2, 64.0), east, True),
                             ((130.0, 1.0, 64.5), north, True), ((136.85, 6.28, 66.7), math.radians(60.0), False),
                             ((138.2, 5.0, 66.0), -north, False), ((138.3, 4.7, 66.0), east, True),
                             ((138.3, 6.2, 66.5), east, True), ((135.5, 8.6, 35.5), north, False),
                             ((135.5, -13.6, 35.5), -north, False), ((135.5, -12.6, 35.5), -north, True)):
        assert d.footing(place, way, 0.8) == good, (place, way)


@check
def strong_ones_of_the_lower_room():
    """Check whether the unit starts a fight with an enemy 6 units away that has not seen it.
    In the middle of the room it starts the fight to avoid walking up to the enemy's blade.
    On the floor beside the middle it holds off because the edge may be in the way."""
    for at, fights in (((140.0, 0.0, 40.8), True), ((140.0, 5.0, 40.0), False)):
        foe = Actor(3, 50, 6, (146.0, at[1], at[2]), 0, 2.0)
        d = Waits("arena6", actors=[foe]).d
        d.s.update(rounds=(90, 0), actors_read=1000)
        assert bool(d.fight(1.0, 1000, at, AHEAD)) == fights, at


@check
def search_stays_on_the_floor():
    """The grid search goes no farther down a side passage of the ramp hall than its floor, nor off the long ramp."""
    d = Waits(3054).d
    for at, beyond, along in (((135.5, -12.0, 35.5), (0, -3), (0, 3)), ((125.0, 6.0, 69.4), (0, 1), (3, 0))):
        search = d.new_search(at)
        assert beyond in search["avoid"] and along not in search["avoid"] and (0, 0) not in search["avoid"], at


@check
def cover_of_the_sixth_level():
    """From the lift's top east into the passage; from the doorway before volume 54 into the side passage on the unit's own
    side of it. None from the gallery behind the doorway."""
    d = Waits(3014).d
    for goal, at, last, count in (("lift6", (127.0, -1.0, 64.5), (132.3, 0.2), 2), (3014, (131.5, 0.2, 64.5), (132.3, 0.2), 1),
                                  (3054, (136.75, -2.74, 35.5), (135.5, -6.6), 3), (3054, (137.5, 1.0, 35.5), (135.5, 6.6), 3),
                                  (3054, (129.0, -5.3, 35.5), None, 0)):
        d.s["goal"] = level6.GOALS.index(goal)
        way = d.cover(at) or ()
        assert len(way) == count and (not way or math.dist(way[-1][:2], last) < 0.01), (goal, at, way)
        # (from the side passages a unit low on rounds goes on to the hall's west weapon)
        if goal == 3054 and way:
            d.s.update(rounds=(0, 0), arms={})
            assert math.dist(d.arms(1000, way[-1])[-1][:2], (128.54, 5.69)) < 0.01, last


@check
def weapons_of_the_lower_room():
    """From the floor on either side and from the middle, a unit low on rounds goes to the weapon that the middle keeps: in a
    lull, or under fire once it has nothing left. (The one by the south wall was visited recently.)"""
    kept, taken = (132.91, 0.93), {level6.ARMS_ROOM[0][0][-1]: 990}
    for at, rounds, hit_at, goes in (((140.5, -6.0, 40.0), (0, 0), 995, True), ((137.0, 0.5, 40.8), (0, 0), 995, True),
                                     ((138.5, 5.5, 40.0), (6, 0), 0, True), ((140.5, -6.0, 40.0), (6, 0), 995, False),
                                     ((140.5, -6.0, 40.0), (90, 0), 0, False)):
        d = Waits("arena6").d
        d.s.update(rounds=rounds, hit_at=hit_at, vitality=Vitality(30.0, 70.0, 1.0, 1.0), actors=[], arms=dict(taken))
        trip = d.begin_take(1000, at)
        assert bool(trip) == goes and (not goes or math.dist(d.frame(trip["place"])[:2], kept) < 0.01), (at, rounds, trip)


@check
def lock_is_waited_in():
    """Wait for the entrance door unless already inside with a vitality reading. The exit requires structure 3
    and either an open door or a position beyond it."""
    w = Waits("door6")
    dev = w.d.s["devices"]
    assert w.stands("door6", (96.0, 0.0, 70.0))
    dev[LOCK_ENTRANCE] = 1.0
    assert w.passes("door6", (96.0, 0.0, 70.0))
    dev[LOCK_EXIT] = 1.0
    assert w.stands("lock6", (100.3, 0.5, 70.0))
    w.d.s["told"]["structure"] = 3
    assert w.passes("lock6", (100.3, 0.5, 70.0))


@check
def lift_comes_up():
    """Wait beside the shaft until the lift is up and 200 ticks have passed since the last goal.
    Allow 60 ticks from the first check or the last low or missing reading. Board from the west."""
    w = Waits("lift6", since=250)
    for tick, place, up in ((300, 0.3, False), (400, 0.1, False), (440, 0.0, False), (460, 0.0, True)):
        w.d.s["devices"][LIFT] = place
        assert w.matches_wait("lift6", level6.LIFT_SIDE, tick, up), tick
    assert w.stands("west6", (124.0, -3.0, 64.5), 480) and w.passes("west6", (121.3, 0.3, 64.5), 490)


@check
def lift_goes_down():
    """The unit starts the lift from the middle of its plate. It looks at the control before each press and presses it
    at most once in 90 ticks until the lift goes. The goal is passed once the unit is below."""
    w = Waits("ride6", since=600)
    assert w.stands("ride6", (124.0, 0.0, 64.9), 680) and not w.lines_sent
    w.slow_look()
    assert w.wait("ride6", ON_LIFT, 690) and w.wait("ride6", ON_LIFT, 692) and not w.lines_sent
    assert w.looks == [level6.LIFT_CONTROL] * 2
    for tick, place, presses in ((700, 0.0, 1), (750, 0.0, 1), (795, 0.0, 2), (900, 0.2, 2), (1200, 0.9, 2)):
        w.d.s["devices"][LIFT] = place
        assert w.wait("ride6", (122.9, 0.1, 64.9 - 22 * place), tick) and not w.passed
        assert w.presses("x-button") == presses, (tick, w.lines_sent)
    assert w.passes("ride6", (122.9, 0.0, 42.7), 1300) and not w.wait(3010, (112.0, 0.0, 70.0))


@check
def great_machine_is_started():
    """The unit starts the great machine in the room below. It faces the control and waits at least 120 ticks
    between presses. At arena6 it tries again if the exit is shut and the machine still reads at most 0.02."""
    w = Waits("panel6", since=1400)
    w.d.s["devices"][GREAT_MACHINE] = 0.0
    assert w.stands("panel6", (131.0, -2.7, 40.0), 1500) and not w.lines_sent
    w.slow_look()
    assert w.wait("panel6", AT_PANEL, 1590) and w.wait("panel6", AT_PANEL, 1592) and not w.lines_sent
    assert w.looks == [level6.CONTROL] * 2
    for goal in ("panel6", "arena6"):
        for tick, presses in ((1600, 1), (1650, 1), (1730, 2)):
            assert w.wait(goal, AT_PANEL, tick) and not w.passed, tick
            assert w.presses("x-button") == presses, (tick, w.lines_sent)
        w.lines_sent.clear()
        del w.d.s["pressed6"]
    w.d.s["devices"][GREAT_MACHINE] = 0.3
    assert w.passes("panel6", AT_PANEL, 1800)


@check
def room_below_is_hunted_through():
    """Unless the machine still reads at most 0.02, the unit can hunt when healed until the door opens.
    It ignores enemies high above the room or in a side opening. The driver plans a route to an enemy on the ring
    by the ramp on that enemy's side."""
    w = Waits("arena6", since=1800, actors=[], hunts={})
    d = w.d
    went, d.approach = [], lambda *a, **k: went.append(a[0])
    for at, gone_to in (((136.0, 0.0, 54.7), False), ((140.0, 10.9, 40.0), False), ((140.0, 4.0, 42.0), True)):
        d.s["actors"] = [Actor(0, 44, 5, at, 0, 0)]
        assert d.hunt(1.0, 1900, AT_PANEL, AHEAD, 30.0) == gone_to == bool(went), at
    for foe, pos, end in (((136.8, 8.7, 42.3), (136.6, 6.5, 40.0), (138.9, 8.3)),
                          ((131.0, -7.0, 42.3), (140.0, 3.5, 40.0), (131.5, -6.1)),
                          ((140.0, 4.0, 40.0), (136.6, 6.5, 40.0), None),       # (one below, or from the ring)
                          ((131.0, -7.0, 42.3), (138.9, -8.3, 42.3), None)):
        way = d.hunt_way(foe, pos)
        assert (way and way[-1][:2]) == end and (way is None or min(q[2] for q in way) < 39.3), (foe, pos, way)
    hunts, d.hunt = [], lambda *a: hunts.append(1) or True
    d.s.update(actors=[], devices={GREAT_MACHINE: 0.3})
    at = (132.0, -4.0, 40.0)
    assert w.wait("arena6", at, 2000) and len(hunts) == 1 and not w.rested
    d.s["vitality"] = Vitality(1, 1, 1.0, 0.5)
    assert w.wait("arena6", at, 2010) and len(hunts) == 1 and w.rested and not w.passed
    d.s["devices"][ARENA_EXIT] = 1.0
    assert w.passes("arena6", at, 2020)


@check
def gallery_doors_in_turn():
    """Each door of the last room's gallery is gone to in its turn, and the unit goes through the one that opens. It
    clears any previous grid search before approaching the door."""
    w = Waits("halls6", since=5000)
    went, w.d.approach = [], lambda goal, box, *a, **k: went.append(geometry.center(box)[1])
    for tick, pos, doors, y in ((5010, (127.0, 0.0, 26.5), (0.0, 0.0), 6.4),
                                (5600, (122.5, 6.4, 28.0), (0.0, 0.0), None),
                                (6210, (122.5, 6.4, 28.0), (0.0, 0.0), -6.4),
                                (6500, (122.5, -6.4, 28.0), (0.0, 0.0), None),
                                (6510, (122.5, -6.4, 28.0), (1.0, 0.0), -8.5),
                                (7500, (122.5, -6.8, 28.0), (0.0, 0.0), -8.5)):
        w.d.s["devices"].update({SOUTH_GALLERY_DOOR: doors[0], NORTH_GALLERY_DOOR: doors[1]})
        w.d.s["search"] = {}
        assert w.wait("halls6", pos, tick) and not w.passed and "search" not in w.d.s
        assert (round(went.pop(), 2) == y if y else w.rested.pop()) and not went and not w.rested, (tick, pos)
    assert "south" in w.passes("halls6", (122.6, -8.2, 28.0), 7600)


# ---- the flight


class Flight:
    """Simulates the vehicle's flight under the driver's control. The vehicle goes where the view points at the
    speed the stick sets. Each sample limits how far the view turns across and up or down."""

    def __init__(self, w):
        self.w, self.d, self.turns, self.tick = w, w.d, [0.0, 0.0], 10000
        d = w.d
        d.look = types.SimpleNamespace(push=self.asked, stick=lambda x, y: (x, y))
        d.look_held, d.running_pace = 0.0, lambda: 30.0
        d.passed = lambda seconds, tick, pos, note: w.passed.append(note) or d.s.update(goal=d.s["goal"] + 1)

    def asked(self, x, y, *more):
        """Stand in for look.push. Note the turn asked for, in degrees, and answer with a stick at rest for a second."""
        self.turns = [x, y]
        return (0, 0), 1.0

    def fly(self):
        """Simulates the flight from the last room until the driver asks to leave the seat.
        Returns the position at that request and the positions visited along the way."""
        d, lines_sent = self.d, self.w.lines_sent
        pos, yaw, pitch, seen = (115.5, 3.0, 27.2), 180.0, 0.0, []
        d.s.update(goal=level6.GOALS.index("board6"), view=(yaw, pitch), facing=(-1.0, 0.0, 0.0))
        assert d.ride_allowed(pos)
        lines_sent.clear()
        for k in range(1400):
            self.tick += 4
            d.s.update(newest_tick=self.tick, seat={"seat": 0, "handle": 7, "place": pos})
            # (the first sample in the seat passes the goal board6)
            assert d.fly(1.0, self.tick, pos) and (k or self.w.passed.pop())
            if self.w.presses("x-button"):
                return pos, seen
            ahead = next((float(l.split()[-1]) for l in lines_sent if "stick left" in l), 0.0)
            yaw += max(-9.0, min(9.0, self.turns[0]))
            pitch += max(-6.0, min(6.0, self.turns[1]))
            self.turns, d.s["view"] = [0.0, 0.0], (yaw, pitch)
            step = facing(yaw, pitch)
            pos = tuple(a + 0.7 * ahead * b for a, b in zip(pos, step))
            seen.append(pos)
            lines_sent.clear()
        raise AssertionError("still in the air at %s" % (pos,))


@check
def flight_of_the_sixth_level():
    """Check both flights from the last room. The first enters volume 80 and returns to the room.
    The unit leaves the vehicle and waits on foot until global 27 is set. It then flies to the landing
    and gets out. Both flights must stay below the kill volume on the way out."""
    w = Waits("board6")
    d, sky = w.d, Flight(w)
    d.s["globals"][27] = 0
    for first_flight, end, low, high in ((True, level6.LOOK_ROUND[-1], 26.5, 28.6),
                                         (False, level6.FLIGHT[-1], 54.4, 57.0)):
        assert d.peeked() == (not first_flight)
        out, seen = sky.fly()
        assert geometry.flat(out, end) < 3.1 and low < out[2] < high, (out, len(seen))
        assert all(q[2] < 51.0 for q in seen if q[0] > 65.0 and abs(q[1]) < 20.0) and max(q[1] for q in seen) > 100.5
        if first_flight:
            d.s.update(seat=None, goal=level6.GOALS.index("board6"))
            # (no boarding until global 27 is set)
            assert not d.fly(1.0, sky.tick + 4, out) and d.peeked() and not d.ride_allowed(out)
            d.s["globals"][27] = 1
    d.s["seat"] = None
    assert not d.fly(1.0, sky.tick + 4, out) and "fly" not in d.s


@check
def boarding_after_a_restore():
    """Replaying the tick of a lost visit to volume 80 cannot start the wait for global 27."""
    for restored in (1100, 1200, 1300):
        d, _, _ = a_driver()
        d.begin_level(1.0, 1000, ORIGIN, "board6", "a check")
        d.s.update(globals={27: 0}, newest_tick=1500, max_tick=1500, peek6=1200)
        d.set_back(2.0, restored, ORIGIN)
        d.s["newest_tick"] = 1500
        assert d.ride_allowed(ORIGIN) == (restored < 1200), restored


@check
def vehicles_for_the_flight():
    """Check how the leader and wingman get separate vehicles in a three-player game.
    On first assignment the wingman gets the nearer available vehicle. The middle one is reserved until volume 80.
    The leader waits up to VEHICLE_WAIT ticks for the wingman to board. If the wait expires first,
    the leader can choose the wingman's vehicle too.
    A lone player skips the wait. After the first flight the wingman gets no new assignment until global 27
    is set or the leader is seated."""
    seat = {"seat": 0, "handle": 9, "place": (100.0, 0.0, 30.0)}
    parked = [objects.Vehicle(n, 0, (115.5, y, 26.5), 1.0, 0.0, 0, 0.0) for n, y in ((7, 3.0), (8, 0.0), (9, -3.0))]
    w = Waits("board6", globals={27: 0}, seat=None, pool_seen=(3, 3))
    d, at = w.d, (116.0, -1.0, 26.5)
    d.vehicles = lambda reads, every=False: parked
    wingman = types.SimpleNamespace(own=at, sits=None, refused=[])
    assert not d.wingman_still_boards(0)
    passenger = other_player.Seat(7, 1, other_player.NOBODY)
    d.followers = [wingman, types.SimpleNamespace(own=(110.0, 3.0, 26.5), sits=passenger)]
    for tick in (1000, 1400):
        car = d.s["other_car"] = d.vehicle_for_wingman(tick, {})
        assert car["handle"] == 9 and car["own"] and "seats" not in car and car["since"] == 1000, car
    assert not d.board(1410, {}, at, AHEAD) and "board" not in d.s
    assert not d.wingman_still_boards(shared_campaign.VEHICLE_WAIT)
    wingman.sits = other_player.Seat(9, 0, other_player.NOBODY)
    d.s["other_car"] = d.vehicle_for_wingman(1100, {})
    assert d.s["other_car"]["handle"] == 9 and not d.wingman_still_boards(0)
    wingman.sits, wingman.refused = None, [9]
    assert d.vehicle_for_wingman(1200, {})["handle"] == 7
    wingman.refused, d.s["board"] = [], {"handle": 9}
    assert d.vehicle_for_wingman(1200, {})["handle"] == 7
    d.s.update(board=None, peek6=1210, newest_tick=1300)
    assert not d.goes_to_fly() and d.vehicle_for_wingman(1300, {}) is None
    d.s["seat"] = seat
    assert d.vehicle_for_wingman(1300, {}) and not d.friends_take(parked[1])


@check
def landing_is_run_over():
    """On the landing the unit starts no fight and has a zero retreat threshold at fly6, siege6 and 3121.
    At board6, the goal before the flight, it still fights and has a positive retreat threshold."""
    at = level6.LANDING
    for goal, runs in (("board6", False), ("fly6", True), ("siege6", True), (3121, True)):
        d = Waits(goal, view=(0.0, 0.0), rounds=(60, 60), energy=False,
                  actors=[Actor(3, 125, 6, (at[0] + 2.5, at[1], at[2]), 3, 1.0)]).d
        d.o["fight"] = 1
        assert d.fight(1.0, 200, at, AHEAD) != runs, goal
        assert (d.turn_back_at(200) == 0.0) == runs, goal


@check
def siege_on_the_landing():
    """On foot on the landing the unit passes the goal fly6 and stands there until global 27 is set. On foot in the room
    where the flight began, it goes back to the goal board6 to take a vehicle again."""
    w = Waits("fly6", globals={27: 0})
    at = (7.0, 139.0, 53.9)
    assert w.passes("fly6", at, 13010) == "on the landing"
    w.d.s["vitality"] = Vitality(1, 1, 1.0, 0.5)
    assert w.stands("siege6", at, 13020)
    w.d.s["globals"][27] = 1
    assert "27" in w.passes("siege6", at, 13030)
    w.d.s["goal"] = level6.GOALS.index("fly6")
    assert w.wait("fly6", (114.0, 2.0, 26.5), 13040) and w.d.goal == "board6"
