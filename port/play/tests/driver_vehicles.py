"""Test how the driver boards, drives and leaves vehicles on the roads of levels four and five.
Start with ride, which sets up a ToyRide simulation. The last group tests how the driver handles
tipping, slopes and bumps that can throw the vehicle into the air."""
import math

from driver import boarding, driving, geometry, later_rides, levels, objects, watches
from driver.enemies import Actor
from driver.levels import level4, level5
from tests.common import ORIGIN, a_driver, check, fighter, load_drive
from tests.driver_levels import at4
from tests.worlds import ToyRide

ROAD = level4.ROAD


def nearest(road, place):
    """The number of the road's place that is nearest to one, seen from above."""
    return min(range(len(road)), key=lambda k: geometry.flat(road[k], place))


FOUND = (10.5, 273.0, -5.4)             # where a vehicle stands that a squad of the fourth level leaves
NEAR_IT = (8.0, 266.7, -5.4)            # a unit some 7 before it
N = nearest(ROAD, FOUND)                # the road's place beside it


def at(q):
    """Return the world position of q, a place in the start's frame. It is a list, so that ToyRide can update it in place
    as the unit or vehicle moves."""
    return list(at4(*q))


# how the road goes a little past the vehicle: from A to B, and the way to its left
A, B = at(ROAD[N + 2]), at(ROAD[N + 3])
LEFT = geometry.heading(A, B) + math.pi / 2.0


def beside(place, off):
    """A place so far to the left of the road there."""
    return place[0] + off * math.cos(LEFT), place[1] + off * math.sin(LEFT), place[2]


def ride(unit=NEAR_IT, vehicle=FOUND, **more):
    """A made-up ride from these places of the start's frame."""
    return ToyRide(load_drive(), at(unit), at(vehicle), **more)


def said(w):
    return "\n".join(w.logs)


def boards(w, seconds=40.0):
    """The unit gets into the vehicle by itself."""
    assert w.run(seconds, lambda w: w.seat), w.logs[-8:]
    return w


def one_enemy(w, place, sight=lambda: 3):
    """Let the driver read one enemy and nobody else. place() and sight() give its place and how well it sees the unit at
    each reading."""
    w.driver.actors = lambda *_: w.driver.s.update(actors=[Actor(0, 60, 3, place(), sight(), 1.0)], team=1)


def enemy_ahead(w):
    """An enemy 12 before the vehicle, wherever it goes."""
    def place():
        h = math.radians(w.head)
        return w.at[0] + 12.0 * math.cos(h), w.at[1] + 12.0 * math.sin(h), w.at[2]
    one_enemy(w, place)


def nobody(w):
    w.driver.actors = lambda *_: w.driver.s.update(actors=[])


@check
def roads_without_a_gap():
    """Both known roads: no step too long or too steep, and the fourth level's ends before its last volume."""
    for road in (ROAD, level5.ROAD):
        for a, b in zip(road, road[1:]):
            assert 0.5 < geometry.flat(a, b) < 40.0 and abs(a[2] - b[2]) < 0.75 * geometry.flat(a, b), (a, b)
    assert math.dist(ROAD[-1], (112.0, 957.1, -8.3)) < 1.0 and len(ROAD) > 100


@check
def vehicle_reconsiders_after_set_back():
    """A boarding attempt from a later tick must not prevent a new choice."""
    w = ride()
    d = w.driver
    d.s.update(board={"t0": 5100, "handle": 7}, free_look=5000)
    assert d.board(5000, w.reads(), w.pos, (1.0, 0.0, 0.0))
    assert d.s["board"]["t0"] == 5000 and d.s["board"]["handle"] != 7


@check
def vehicle_idle_at_a_sharp_turn():
    """After 45 ticks at a stand in a sharp turn, keep creeping even as the vehicle starts to roll."""
    d = ride().driver
    r = dict(i=1, idle=0, slow=0, held=0, back=-1)
    road = ((0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
    for tick, turn, moved, idle, stick in ((15, 110, 0, 15, 0), (30, 110, 1, 0, 0),
                                          (45, 110, 0, 15, 0), (60, 110, 0, 30, 0), (75, 110, 0, 45, 0.6),
                                          (90, 110, 1, 45, 0.6), (105, 80, 1, 0, 0.6)):
        assert d.wheel(tick, {}, road[0], r, {}, road, road[0], turn, 0, 0, 15, moved) == stick
        assert r["idle"] == idle, (tick, r)


@check
def vehicle_chooses_the_right_height():
    """Check that the driver chooses the road at the vehicle's height where two roads cross.
    The upper road has a point at the crossing. The lower road crosses halfway between two points."""
    road = ((0, 0, 5), (5, 0, 5), (10, 0, 5), (10, 5, 5), (5, 5, 2), (5, 1, 0), (5, -1, 0))
    r = {"i": None}
    assert driving.Driving.on_the_road(r, (5, 0, 0), road) == (0.0, 0.5)
    assert r["i"] == 6
    r["i"] = None
    assert driving.Driving.on_the_road(r, (5, 0, 5), road) == (0.0, 1.0)
    assert r["i"] == 1


@check
def vehicle_turn_limits():
    """Clamp both axes before scaling, keep the yaw and clamped push for the next sample and log the full error."""
    w = ride()
    d, pos = w.driver, w.at
    seat = dict(seat=0, handle=7, forward=(1, 0, 0), up=(0, 0, 1), speed=(0, 0, 0))
    d.s.update(seat=seat, view=(0.0, 80.0))
    r = d.ride_so_far(10.0, 5000, pos, seat)
    r["gain"] = 1.5
    d.way_on = lambda *args: 120.0
    turns = []
    d.steer_view = lambda *args: turns.append(args) or []
    assert d.ride(10.5, 5015, {}, pos)
    assert r["push"] == (0.0, 60.0) and turns == [(90.0, -90.0, 15, 3.0)]
    assert "the view +120" in w.logs[-1], w.logs[-1]


@check
def vehicle_taken_and_driven():
    """A vehicle that nobody drives is found, gone to, entered from beside it, and driven along the road to its end,
    the goals on the way passed; set back in its seat it goes on from there, and it fires at an enemy ahead."""
    w = ride((ROAD[N][0] + 1.0, ROAD[N][1] - 6.0, ROAD[N][2]))
    w.boxes = [(53, at(ROAD[N + 6]), 1.5), (55, at(ROAD[N + 13]), 1.5), (56, at(ROAD[N + 18]), 2.0)]
    boards(w)
    assert w.run(120.0, lambda w: w.driver.goals[w.driver.s["goal"]] == 1057), w.logs
    for words in ("that nobody drives", "in the vehicle, seat 0", "goal 1055 done", "goal 1056 done"):
        assert words in said(w), (words, w.logs)
    # set back in its seat: 500 ticks, and 7 of the road's places
    was = w.driver.s["ride"]["i"]
    w.tick, w.at, w.speed = w.tick - 500, at(ROAD[was - 7]), 0.0
    w.run(1.0)
    assert w.seat and w.driver.s["ride"]["i"] <= was - 5, (w.driver.s["ride"], w.logs[-6:])
    enemy_ahead(w)
    w.run(8.0)
    assert w.fired > 180, "let go of between two samples: %d of 240 ticks" % w.fired
    nobody(w)
    assert w.run(600.0, lambda w: not w.seat) and "the road's end" in said(w), w.logs[-12:]
    assert geometry.flat(w.at, at(ROAD[-1])) < 8.0, (w.at, w.logs[-5:])


@check
def vehicle_entered_from_every_side():
    """Either kind of the fourth level's, from eight places round it: in at the first press or the second."""
    for kind in level4.RIDES:
        for k in range(8):
            way = math.radians(45.0 * k)
            w = ride((FOUND[0] + 3.0 * math.cos(way), FOUND[1] + 3.0 * math.sin(way), FOUND[2]))
            w.KIND, w.yaw = kind, 45.0 * k
            boards(w, 15.0)
            assert 1 <= said(w).count("the action button at the vehicle") <= 2, (kind, k, w.logs)


@check
def vehicle_entered_by_a_wedged_unit():
    """A unit that cannot move, held beside another vehicle say, but has the seat within reach presses from there."""
    w = ride((FOUND[0] + 0.95, FOUND[1], FOUND[2]))
    w.yaw = 0.0
    w.head = geometry.half_turn(geometry.bearing(w.at, w.pos) + 180.0)
    stands = list(w.pos)

    def held(w):
        w.pos[:] = stands
        return w.seat
    assert w.run(40.0, held), w.logs[-6:]


def fifth_level_ride():
    """A ride in the fifth level's vehicle, with the unit beside it at the level's first goal."""
    return ride((167.4, 951.2, -5.4), (169.1, 952.3, -5.1), goal=2003)


@check
def vehicle_of_the_fifth_level():
    """The fifth level's big one, from the level's first step to the end of its road, and not into it again there. Its
    gun gets a separate trigger pull for each shot, with at least 40 ticks between pulls."""
    w = fifth_level_ride()
    w.boxes = [(n, at(min(level5.ROAD, key=lambda q: geometry.flat(q, levels.WAYS[2000 + n][-1]))), 3.0)
               for n in (3, 9, 12, 63, 17)]
    boards(w, 30.0)
    enemy_ahead(w)
    w.fired, pulls = 0, 0
    for _ in range(100):
        was = w.trigger
        w.run(0.1)
        pulls += w.trigger and not was
    assert 3 <= pulls <= 9 and w.fired < 150, (pulls, w.fired)
    nobody(w)
    assert w.run(400.0, lambda w: not w.seat) and "the road's end" in said(w), w.logs[-8:]
    assert geometry.flat(w.at, at(level5.ROAD[-1])) < 8.0 and w.driver.goals[w.driver.s["goal"]] == 2113, w.at
    w.run(10.0)
    assert not w.seat, w.logs[-6:]


@check
def gun_turned_aside():
    """Check that the fifth level's vehicle stays on the road while firing behind it.
    The gun can fire at an enemy ahead. After passing it, the gun turns back only
    when the enemy sees the unit. It holds fire when the blast could reach the unit."""
    w = boards(fifth_level_ride(), 30.0)
    enemy, sight = (w.at[0] + 6.0, w.at[1], w.at[2]), 0
    one_enemy(w, lambda: enemy, lambda: sight)
    assert w.run(60.0, lambda w: w.at[0] > enemy[0] + 1.0), w.at
    w.fired = 0                             # (only the shots after it was passed count)
    assert w.run(60.0, lambda w: w.at[0] > enemy[0] + 6.0), w.at
    assert not w.fired and abs(geometry.half_turn(w.yaw - w.head)) < 20.0, (w.fired, w.yaw, w.head)
    sight, was = 3, tuple(w.at)
    assert w.run(8.0, lambda w: w.fired), (w.yaw, w.head)
    assert abs(geometry.half_turn(w.yaw - w.head)) > 110.0, (w.yaw, w.head)
    w.run(1.0)
    assert geometry.flat(w.at, was) > 4.0 and w.driver.s["ride"]["held"] == 0, (was, w.at)
    off = min(geometry.off_line(at(a), at(b), w.at).beside for a, b in zip(level5.ROAD, level5.ROAD[1:]))
    assert off < 1.5, (off, w.at)
    one_enemy(w, lambda: (w.at[0] - 2.0, w.at[1], w.at[2]))
    w.run(1.0)
    w.fired = 0
    w.run(4.0)
    assert not w.fired


@check
def vehicle_keeps_off_a_group():
    """The fifth level's vehicle backs off from three enemies close ahead that see the unit, and stands where its gun
    reaches them. It drives on past two, past three that see nothing, and once the three are gone."""
    w = boards(fifth_level_ride(), 30.0)
    w.run(5.0)
    x, y, z = w.at
    group = [Actor(i, 60, 3, (x + 8.0, y + i - 1.0, z), 3, 1.0) for i in range(3)]
    w.driver.actors = lambda *_: w.driver.s.update(actors=group, team=1)
    w.fired = 0
    w.run(20.0)
    assert "3 that see the unit ahead" in said(w), w.logs[-6:]
    assert -6.0 < w.at[0] - x < -1.0 and w.fired and not w.driver.s["ride"]["held"], (x, w.at, w.fired)
    for left in (group[:2], [a._replace(sight=0) for a in group], []):
        w.driver.actors = lambda *_, left=left: w.driver.s.update(actors=left, team=1)
        was = w.at[0]
        w.run(2.0)
        assert w.at[0] > was + 2.0, (left, was, w.at)


@check
def gun_leads_its_target():
    """Check where the fifth level's gun aims, and how far to a side of the target the view may be when a gun fires.
    That gun leads the same target by 6 ticks if it last aimed at it 1 to 30 ticks ago. Otherwise it uses the
    current position. At a distance of 10 it fires within 2.5 degrees of the target. The fourth level's gun
    keeps firing within 6 degrees at that distance."""
    (d, _, _), r = fighter([]), {}
    d.s["level"] = 5

    def target(tick, x, record=0):
        d.s["actors"] = [Actor(record, 60, 3, (x, 10.0, 0.0), 3, 1.0)]
        return d.gun_target(tick, r, ORIGIN).place
    assert target(1000, 1.0) == (1.0, 10.0, 0.0) and target(1006, 2.0) == (3.0, 10.0, 0.0), r
    assert target(1012, 2.5) == (3.0, 10.0, 0.0) and target(1018, 4.0, 1) == (4.0, 10.0, 0.0), "another one"
    assert target(1100, 5.0, 1) == (5.0, 10.0, 0.0), "too long ago"
    for level, off, fires in ((5, 2.0, True), (5, 4.0, False), (4, 4.0, True), (4, 8.0, False)):
        d.s["level"] = level
        foe = Actor(0, 60, 3, (10.0 * math.cos(math.radians(off)), 10.0 * math.sin(math.radians(off)), 0.2), 3, 1.0)
        assert d.gun(ORIGIN, 0.0, 0.0, foe)[1] == fires, (level, off)


@check
def vehicles_left_alone():
    """One that is driven, far off, high up, or that a unit may not enter; none with the option off, nor before the
    goals that want one."""
    wrecked = (objects.WRECK[1], 0)
    closed_to_players = (0, objects.CLOSED[1] << 8)  # second byte of the vehicle flags
    for more in ({"taken": True}, {"vehicle": (10.5, 300.0, -5.4)}, {"vehicle": (10.5, 273.0, -1.0)},
                 {"opts": ("ride=0",)}, {"goal": 1041}, {"flags": wrecked}, {"flags": closed_to_players}):
        w = ride(**more)
        w.run(12.0)
        assert not w.seat and "to the vehicle" not in said(w), (more, w.logs)
        assert ("not to be entered: kind 2" in said(w)) == ("flags" in more), (more, w.logs)


@check
def vehicle_turned_back_up():
    """Thrown out of it as it goes over, the unit turns it back up by the button beside it, and gets in again."""
    w = ride()
    w.seat = 1
    w.run(3.0)
    w.up = -0.2
    assert w.run(1.0, lambda w: not w.seat), w.logs[-4:]
    w.up, w.speed = 0.1, 0.0
    boards(w, 20.0)
    assert w.up > 0.9 and said(w).count("to turn it back up") == 1, w.logs[-8:]


@check
def vehicle_round_a_crate():
    """A crate beside the road's middle holds it, and it goes round that on the road's side."""
    middle = [(a + b) / 2.0 for a, b in zip(A, B)]
    for off in (0.6, -0.6):
        crate = beside(middle, off)[:2]
        w = boards(ride(wall=lambda p: math.dist(p, crate) < 1.6))
        assert w.run(90.0, lambda w: geometry.flat(w.at, at(ROAD[N + 4])) < 4.0) and w.seat, (off, w.logs[-8:])
        bumps = w.driver.s["ride"].get("bumps")
        assert bumps and bumps[0]["n"] <= 3, bumps


@check
def vehicle_round_another_one():
    """A big one that nobody drives stands across the road: round it, with no touch."""
    big = beside(A, 0.8)
    w = boards(ride(other=(6, big), wall=lambda p: math.dist(p, big[:2]) < 3.0))
    assert w.run(90.0, lambda w: geometry.flat(w.at, at(ROAD[N + 4])) < 4.0) and w.seat, w.logs[-8:]
    assert not w.driver.s["ride"].get("bumps") and "another vehicle, kind 6" in said(w), w.logs[-8:]


@check
def vehicle_past_one_beside_the_road():
    """One that stands still well beside the road is not steered round: the road is planned past it."""
    w = boards(ride(other=(3, beside(A, 4.5))))
    while geometry.flat(w.at, A) > 3.0 and w.t < 200.0:
        w.run(0.2)
    assert w.seat and not w.driver.s["ride"]["others"], w.driver.s["ride"]


@check
def vehicle_left_behind_on_the_road():
    """Check that the unit goes back along the road to fetch a vehicle and records it as driven.
    The vehicle is beyond the usual search distance NEAR but within the road's RIDE_BACK limit."""
    far = sum(geometry.flat(ROAD[k - 1], ROAD[k]) for k in range(N + 1, N + 4))
    assert boarding.NEAR < far < level4.RIDE_BACK, far
    w = boards(ride(ROAD[N + 3], ROAD[N]), 60.0)
    assert "back along the road for the vehicle of kind 2" in said(w), w.logs
    w.run(1.0)
    assert len(w.driver.s["ridden"]) == 1, w.logs[-4:]


@check
def vehicle_that_points_back():
    """One on wheels turns only as it rolls. When it points back down the road the unit drives it round
    and makes headway within 20 seconds."""
    w = ride(ROAD[N], ROAD[N])
    w.seat, w.spot = 1, False
    w.head = w.yaw = geometry.bearing(ROAD[N], ROAD[N - 1])
    w.run(20.0)
    assert w.seat and geometry.flat(w.at, at(ROAD[N])) > 5.0 and w.driver.s["ride"]["i"] > N, (w.at, w.logs[-6:])


@check
def vehicle_left_before_the_last_volume():
    """A gap lies before the last volume. The unit leaves the vehicle near the gap and runs on foot. The test places
    the unit at the road's end. Then comes the fourth level's end, and the next level."""
    last = nearest(ROAD, (22.0, 921.5))
    w = ride(ROAD[last - 2], ROAD[last - 2], goal=1065)
    w.seat = 1
    assert w.run(60.0, lambda w: not w.seat), w.logs[-5:]
    assert level4.LAST_GAP < w.driver.frame(w.pos)[1] < 933.0, w.logs[-5:]
    w.run(10.0)
    assert not w.seat and said(w).count("the rest is walked") == 1 and "to the vehicle" not in said(w), w.logs[-9:]
    assert "on foot before the last volume" in said(w) and "back along the trail" not in said(w), w.logs[-9:]
    # The horizontal distance from the road near the gap to the last volume must fit within the run.
    # At goal 1065 the unit can run even with ammunition left.
    assert levels.RUSH[1065] > geometry.flat(ROAD[last], (119.4, 955.6)), "a run from there on, with or without rounds"
    w.pos = at(ROAD[-1])
    w.boxes = [(65, w.pos, 3.0)]
    w.run(3.0)
    assert w.driver.goals[w.driver.s["goal"]] == "end4", w.logs[-5:]
    reads = w.reads
    w.reads = lambda: dict(reads(), **{watches.VOLUMES: 117})
    w.run(2.0)
    assert "after the fourth level: volumes 117" in said(w), w.logs[-5:]


@check
def seats_not_to_be_driven():
    """With riding off, leave seat 3 on level four and the driver's seat on level three, and stay out."""
    for seat, level in ((3, 4), (0, 3)):
        w = ride((9.0, 272.0, -5.4))
        w.seat, w.place_no, w.driver.s["level"] = 1, seat, level
        w.driver.s["take"], w.driver.o["ride"] = {"t0": 5000}, 0
        assert w.run(8.0, lambda w: not w.seat), (seat, w.logs)
        w.run(8.0)
        assert not w.seat and "take" not in w.driver.s and len(w.driver.s["seat_bad"]) == 1, (seat, w.logs)
        assert "not to be driven" in said(w) and "out of the seat" in said(w), (seat, w.logs)


@check
def vehicle_held_by_a_wall():
    """A wall across the road: back, again and again, then out of it and on by foot, and not back into it at once."""
    far = at(ROAD[N + 4])[1]
    w = boards(ride(wall=lambda p: p[1] > far))
    assert w.run(200.0, lambda w: not w.seat) and "held too long" in said(w), w.logs
    w.run(20.0)
    assert not w.seat, w.logs[-5:]


# ---- as it tips over


@check
def vehicle_tips_over_a_rock():
    """At a thing it rides up on the stick is let go: it comes back and goes round. Without that rule it turns over."""
    a, b = at(ROAD[N]), at(ROAD[N + 1])
    rock = (a[0] + 0.45 * (b[0] - a[0]) + 0.5, a[1] + 0.45 * (b[1] - a[1])), 1.7
    tip, lost = driving.TIP, driving.TIP_LOST
    try:
        for rule in (True, False):
            driving.TIP, driving.TIP_LOST = (tip, lost) if rule else (-9.0, -9.0)
            w = ride(ROAD[N], ROAD[N], goal=1053, rock=rock)
            w.seat = 1
            w.run(60.0, lambda w: not w.seat or geometry.flat(w.at, b) < 3.0)
            assert bool(w.seat) == (w.least > 0.0) == ("the vehicle tips" in said(w)) == rule, (rule, w.least, w.logs)
    finally:
        driving.TIP, driving.TIP_LOST = tip, lost


def let_go(samples, stick=1.0, speed=4.5):
    """Apply the tipping rule to a sequence of vehicle readings.
    Each sample gives the ticks since the previous reading and the vertical component of the vehicle's upward axis.
    Return the list of decisions, the state the rule keeps and the final tick.
    True means the driver releases the stick for that sample."""
    d, _, _ = a_driver()
    kept, tick, got = {"back": -1}, 5000, []
    for ticks, up in samples:
        tick += ticks
        got.append(d.tips(kept, tick, up, stick, speed))
    return got, kept, tick


@check
def tipping_told_from_a_slope():
    """Over this lip the driver lets go until the upward axis recovers. At low speed, backing onto something
    clears the reverse timer on recovery here. Driving forward onto it sets 30 ticks in reverse. On this slope
    the driver lets go only briefly. At a steady slant it drives on after TIP_LONG ticks."""
    lip = ((11, 0.98), (10, 0.93), (13, 0.01), (10, -0.58), (12, -0.99), (12, 0.40), (13, 0.98))
    assert let_go(lip)[0] == [False, False, True, True, True, True, False]
    up_on = ((8, 0.97), (6, 0.84), (6, 0.61), (6, 0.52), (6, 0.58))
    got, kept, _ = let_go(up_on + ((6, 0.90),), -1.0, 0.3)
    assert got == [False, False, True, True, False, False] and kept["back"] == -1, (got, kept)
    got, kept, tick = let_go(up_on, 1.0, 0.3)
    assert got[-1] is False and kept["back"] == tick + 30, (got, kept)
    slope = let_go([(6, 0.98), (4, 0.94), (4, 0.61), (2, 0.55), (4, 0.58), (5, 0.54), (4, 0.53)] +
                   [(8, 0.60), (6, 0.58)] * 12)[0]
    assert sum(slope) <= 3 and not any(slope[7:]), slope
    slant = let_go([(6, 0.9), (6, 0.6)] + [(6, 0.6)] * 20)[0]
    assert 4 <= sum(slant) <= driving.TIP_LONG // 6 + 1 and not any(slant[-10:]), slant


@check
def vehicle_slows_before_a_lip():
    """Check that the driver slows before a bump that can throw the vehicle into the air.
    Near the bump the forward stick must be at SLOW_STICK and tips_at less than 31 ticks old, enough to
    request the fight sample rate. ToyRide uses its own interval. The stick returns to full speed afterward.
    Each marked bump must lie along the road."""
    k = nearest(ROAD, (-35.0, 802.7))
    w = ride(ROAD[k - 1], ROAD[k - 1], goal=1062)
    w.seat, seen = 1, []
    while w.t < 60.0 and geometry.flat(w.driver.frame(w.at), ROAD[k + 1]) > 3.0:
        w.run(0.2)
        seen.append((w.driver.frame(w.at)[:2], w.feet[1], w.driver.s.get("tips_at", 0) > w.tick - 31))
    x, y, far = min(level4.SLOW, key=lambda q: math.dist(q[:2], (-34.6, 802.4)))
    before = [q for q in seen if math.dist(q[0], (x, y)) < far - 2.0]           # (samples are up to 1.7 apart)
    assert before and all(abs(stick - level4.SLOW_STICK) < 0.01 and often for _, stick, often in before), before
    assert seen[-1][1] == 1.0, seen[-3:]
    for x, y, far in level4.SLOW:
        assert min(geometry.off_line(a, b, (x, y)).beside for a, b in zip(ROAD, ROAD[1:])) < 1.5, (x, y)


@check
def vehicle_approach_limits():
    """Check the limits of two helpers. point_on_segment stops at the ends of its stretch of road. A step toward a parked
    vehicle takes 3 to 12 ticks."""
    a, b = (1, 2, 3), (5, 4, 9)
    assert [boarding.point_on_segment(a, b, k) for k in (-1, 0.5, 2)] == [a, (3, 3, 6), b]
    assert [later_rides.approach_ticks(d) for d in (0.0, 0.29, 10.0)] == [3, 5, 12]
