"""The sixth level: its play begun, the blade it begins with, its waits, and the flight at its end."""
import math
import struct
import types

from driver import geometry, levels, objects, shared_campaign, watches
from driver.levels import level3, level4, level5, level6
from tests.common import AHEAD, ORIGIN, Waits, a_driver, check

ON_LIFT, AT_PANEL = (122.9, 0.1, 64.5), (147.7, 5.9, 40.8)


def world(place, count=level6.VOLUMES):
    return {watches.VOLUMES: count, watches.PLACE: struct.pack("<3f", *place),
            watches.FACING: struct.pack("<3f", *AHEAD)}


@check
def sixth_level_ways():
    """Its goals are its own, and their known ways are joined end to end."""
    goals = [g for g in level6.GOALS if isinstance(g, int)]
    assert level6.GOALS[-1] == "end6" and len(set(level6.GOALS)) == len(level6.GOALS)
    assert not set(goals) & set(level3.GOALS + level4.GOALS + level5.GOALS)
    assert all(0 <= g - level6.THOUSAND < level6.VOLUMES and levels.DWELL[g] == 5 for g in goals)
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
    """After the fifth level, or by the level list: the A button through its two opening scenes, and its play begun at
    its start, with no vehicle taken there."""
    for from_fifth in (True, False):
        d, sent, logs = a_driver([] if from_fifth else ["resume=3003"])
        d.s["lvl"], seconds = 1.0, 5000.0
        if from_fifth:
            d.begin_level(1.0, 50000, (490.0, 1.7, -7.5), 2066, "a check")
            d.s.update(goal=len(level5.GOALS) - 1, passed=[("aboard5", 49490)])
            d.sample(seconds, 49500, world((476.0, -34.0, -5.6), level5.VOLUMES))
        for tick in range(0, 1000, 60):                 # (a scene, the unit 160 away)
            seconds += 2.0
            d.sample(seconds, tick, world((-23.7, -0.4, -56.2)))
            assert d.level != 6, logs
        assert 5 <= sum("a-button" in l for l in sent) <= 7, sent
        for tick in (7, 12, 40):
            seconds += 2.0
            d.sample(seconds, tick, world(level6.PLAY_START + (75.0,)))
        assert d.level == 6 and d.goal == 3003 and "the sixth level's play begins" in "\n".join(logs), logs
        assert not d.board(4000, {}, ORIGIN, AHEAD) and not d.fetch(4000, {}, ORIGIN)


@check
def friends_of_the_sixth_level():
    """Team 3 are the unit's friends there, and enemies in every level before."""
    d = Waits(3003).d
    for level, enemies in ((6, [False, True, False, True]), (5, [False, False, True, True])):
        d.s["level"] = level
        assert [d.enemy(team) for team in (1, 2, 3, 6)] == enemies, level


# ---- the blade


@check
def blade_is_told_by_its_pulls():
    """The blade the unit begins with is known by four pulls that spend nothing, and changed for the other weapon; one
    that spends is none, nor is the other one in hand then, too hot to fire."""
    for spends, blade in ((0.0, True), (0.01, False)):
        d, sent, _ = a_driver()
        d.s.update(energy=True, rounds=(100, 90), level=6)
        for i in range(14):
            d.s.update(weapon=0x30001, pulls=i)
            d.blade(20 * i, {watches.HELD: 0, watches.weapon_specs(0)[2]: struct.pack("<f", spends * i)})
        assert sent == ["+0 press y-button 4t"] * (2 * blade) and bool(d.s.get("blades")) == blade, (spends, sent)
        for i in range(14, 24):
            d.s.update(weapon=0x40002, pulls=i)
            d.blade(20 * i, {watches.HELD: 1, watches.weapon_specs(1)[2]: struct.pack("<f", 0.4)})
        assert len(sent) == 2 * blade and 0x40002 not in d.s.get("blades", ()), (spends, sent)


@check
def blade_of_the_seventh_level():
    """The one taken up there is known by its kind at once, and kept in hand while a part is cut."""
    d, sent, _ = a_driver()
    d.s.update(energy=True, rounds=(100, 24), pulls=0, level=7, weapon=0x50003, cutting=195)
    reads = {watches.HELD: 1, watches.weapon_specs(1)[2]: struct.pack("<f", 0.3), watches.BLADE_TYPE: 0xe0010004,
             watches.magazine_specs(1)[0]: 0xe0010004}
    d.blade(200, reads)
    assert d.s["blades"] == [0x50003] and not sent
    d.blade(300, reads)
    assert sent == ["+0 press y-button 4t"]


@check
def blade_has_no_rounds():
    """Of two weapons with a charge, the one that is the blade counts as empty."""
    reads = {watches.HELD: 0}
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
                             ((130.0, 1.0, 64.5), north, True)):
        assert d.footing(place, way, 0.8) == good, (place, way)


@check
def lock_is_waited_in():
    """The door before it by its device, and the lock by the structure that is loaded, not by its far door alone."""
    w = Waits("door6")
    dev = w.d.s["dev"]
    assert w.stands("door6", (96.0, 0.0, 70.0))
    dev[228] = 1.0
    assert w.passes("door6", (96.0, 0.0, 70.0))
    dev[229] = 1.0
    assert w.stands("lock6", (100.3, 0.5, 70.0))
    w.d.s["ex"]["structure"] = 3
    assert w.passes("lock6", (100.3, 0.5, 70.0))


@check
def lift_comes_up():
    """The lift is waited for beside its shaft until it stands at the top for a while, and got onto from the west."""
    w = Waits("lift6", since=250)
    for tick, place, up in ((300, 0.3, False), (400, 0.1, False), (440, 0.0, False), (460, 0.0, True)):
        w.d.s["dev"][222] = place
        assert w.passes("lift6", (126.3, 0.1, 64.5), tick) if up else w.stands("lift6", (126.3, 0.1, 64.5), tick), tick
    assert w.stands("west6", (124.0, -3.0, 64.5), 480) and w.passes("west6", (121.3, 0.3, 64.5), 490)


@check
def lift_goes_down():
    """From its middle, its control looked at before each press and pressed once in 90 ticks until it goes; the ride is
    over below."""
    w = Waits("ride6", since=600)
    assert w.stands("ride6", (124.0, 0.0, 64.9), 680) and not w.pressed
    w.slow_look()
    assert w.wait("ride6", ON_LIFT, 690) and w.wait("ride6", ON_LIFT, 692) and not w.pressed
    assert w.looks == [level6.LIFT_CONTROL] * 2
    for tick, place, presses in ((700, 0.0, 1), (750, 0.0, 1), (795, 0.0, 2), (900, 0.2, 2), (1200, 0.9, 2)):
        w.d.s["dev"][222] = place
        assert w.wait("ride6", (122.9, 0.1, 64.9 - 22 * place), tick) and not w.passed
        assert w.presses("x-button") == presses, (tick, w.pressed)
    assert w.passes("ride6", (122.9, 0.0, 42.7), 1300) and not w.wait(3010, (112.0, 0.0, 70.0))


@check
def great_machine_is_started():
    """In the room below: its control looked at and pressed from beside it, once in 120 ticks while the machine is at
    0."""
    w = Waits("panel6", since=1400)
    w.d.s["dev"][242] = 0.0
    assert w.stands("panel6", (131.0, -2.7, 40.0), 1500) and not w.pressed
    w.slow_look()
    assert w.wait("panel6", AT_PANEL, 1590) and w.wait("panel6", AT_PANEL, 1592) and not w.pressed
    assert w.looks == [level6.CONTROL] * 2
    for goal in ("panel6", "arena6"):
        for tick, presses in ((1600, 1), (1650, 1), (1730, 2)):
            assert w.wait(goal, AT_PANEL, tick) and not w.passed and w.presses("x-button") == presses, (tick, w.pressed)
        w.pressed.clear()
        del w.d.s["pressed6"]
    w.d.s["dev"][242] = 0.3
    assert w.passes("panel6", AT_PANEL, 1800)


@check
def room_below_is_hunted_through():
    """With a full shield; with less the unit stands, until the room's door is open. One that flies 10 over it, or
    stands in an opening of its side, is not gone to; one on the ring round it by the ramp on its own side."""
    w = Waits("arena6", since=1800, actors=[], hunts={})
    d = w.d
    went, d.approach = [], lambda *a, **k: went.append(a[0])
    for at, gone_to in (((136.0, 0.0, 54.7), False), ((140.0, 10.9, 40.0), False), ((140.0, 4.0, 42.0), True)):
        d.s["actors"] = [(0, 44, 5, at, 0, 0, 0, 0)]
        assert d.hunt(1.0, 1900, AT_PANEL, AHEAD, 30.0) == gone_to == bool(went), at
    for foe, pos, end in (((136.8, 8.7, 42.3), (136.6, 6.5, 40.0), (138.9, 8.3)),
                          ((131.0, -7.0, 42.3), (140.0, 3.5, 40.0), (131.5, -6.1)),
                          ((140.0, 4.0, 40.0), (136.6, 6.5, 40.0), None),       # (one below, or from the ring)
                          ((131.0, -7.0, 42.3), (138.9, -8.3, 42.3), None)):
        way = d.hunt_way(foe, pos)
        assert (way and way[-1][:2]) == end and (way is None or min(q[2] for q in way) < 39.3), (foe, pos, way)
    hunts, d.hunt = [], lambda *a: hunts.append(1) or True
    d.s.update(actors=[], dev={242: 0.3})
    at = (132.0, -4.0, 40.0)
    assert w.wait("arena6", at, 2000) and len(hunts) == 1 and not w.rested
    d.s["vit_now"] = (1, 1, 1.0, 0.5)
    assert w.wait("arena6", at, 2010) and len(hunts) == 1 and w.rested and not w.passed
    d.s["dev"][238] = 1.0
    assert w.passes("arena6", at, 2020)


@check
def gallery_doors_in_turn():
    """Each door of the last room's gallery is gone to in its turn, and the unit goes through the one that opens. It
    never searches for another way there."""
    w = Waits("halls6", since=5000)
    went, w.d.approach = [], lambda goal, box, *a, **k: went.append(box[3][1] + 0.4)
    for tick, pos, doors, y in ((5010, (127.0, 0.0, 26.5), (0.0, 0.0), 6.4),
                                (5600, (122.5, 6.4, 28.0), (0.0, 0.0), None),
                                (6210, (122.5, 6.4, 28.0), (0.0, 0.0), -6.4),
                                (6500, (122.5, -6.4, 28.0), (0.0, 0.0), None),
                                (6510, (122.5, -6.4, 28.0), (1.0, 0.0), -8.5),
                                (7500, (122.5, -6.8, 28.0), (0.0, 0.0), -8.5)):
        w.d.s["dev"].update({215: doors[0], 221: doors[1]})
        w.d.s["search"] = {}
        assert w.wait("halls6", pos, tick) and not w.passed and "search" not in w.d.s
        assert (round(went.pop(), 2) == y if y else w.rested.pop()) and not went and not w.rested, (tick, pos)
    assert "south" in w.passes("halls6", (122.6, -8.2, 28.0), 7600)


# ---- the flight


class Flight:
    """The sky for the level's vehicle: it goes where the view points as fast as the stick says, and the view turns by
    what the driver asks of it, 9 degrees a sample at the most."""

    def __init__(self, w):
        self.w, self.d, self.turns, self.tick = w, w.d, [0.0, 0.0], 10000
        d = w.d
        d.look = type("L", (), {"push": lambda _, x, y, *more: self.asked(x, y), "stick": lambda _, x, y: (x, y)})()
        d.look_held, d.running_pace = 0.0, lambda: 30.0
        d.passed = lambda seconds, tick, pos, note: w.passed.append(note) or d.s.update(goal=d.s["goal"] + 1)

    def asked(self, x, y):
        self.turns = [x, y]
        return (0, 0), 1.0

    def fly(self):
        """From the last room's seat until it is left: (where that is, the places flown over)."""
        d, pressed = self.d, self.w.pressed
        pos, yaw, pitch, seen = (115.5, 3.0, 27.2), 180.0, 0.0, []
        d.s.update(goal=level6.GOALS.index("board6"), view=(yaw, pitch), fw_seen=(-1.0, 0.0, 0.0))
        assert d.by_road(pos)
        pressed.clear()
        for k in range(1400):
            self.tick += 4
            d.s.update(prev_tick=self.tick, seat={"seat": 0, "handle": 7, "place": pos})
            assert d.fly(1.0, self.tick, pos) and (k or self.w.passed.pop())
            if self.w.presses("x-button"):
                return pos, seen
            ahead = next((float(l.split()[-1]) for l in pressed if "stick left" in l), 0.0)
            yaw += max(-9.0, min(9.0, self.turns[0]))
            pitch += max(-6.0, min(6.0, self.turns[1]))
            self.turns, d.s["view"] = [0.0, 0.0], (yaw, pitch)
            h, v = math.radians(yaw), math.radians(pitch)
            step = math.cos(h) * math.cos(v), math.sin(h) * math.cos(v), math.sin(v)
            pos = tuple(a + 0.7 * ahead * b for a, b in zip(pos, step))
            seen.append(pos)
            pressed.clear()
        raise AssertionError("still in the air at %s" % (pos,))


@check
def flight_of_the_sixth_level():
    """From the last room's seat place by place, first a dip and back until global 27 is set, then to the landing, where
    the seat is left; under the box that kills over the way out."""
    w = Waits("board6")
    d, sky = w.d, Flight(w)
    d.s["globals"][27] = 0
    for end, low, high in ((level6.LOOK_ROUND[-1], 26.5, 28.6), (level6.FLIGHT[-1], 54.4, 57.0)):
        assert d.peeked() == (end is level6.FLIGHT[-1])
        out, seen = sky.fly()
        assert geometry.flat(out, end) < 3.1 and low < out[2] < high, (out, len(seen))
        assert all(q[2] < 51.0 for q in seen if q[0] > 65.0 and abs(q[1]) < 20.0) and max(q[1] for q in seen) > 100.5
        if end is level6.LOOK_ROUND[-1]:
            d.s.update(seat=None, goal=level6.GOALS.index("board6"))
            # (no vehicle until then)
            assert not d.fly(1.0, sky.tick + 4, out) and d.peeked() and not d.by_road(out)
            d.s["globals"][27] = 1
    d.s["seat"] = None
    assert not d.fly(1.0, sky.tick + 4, out) and "fly" not in d.s


@check
def vehicles_for_the_flight():
    """Before the flight the first two of three players have a vehicle each: the wingman's is the nearer to it of the
    two that no friend takes, the first waits until it sits there, but not for ever, and takes the other. None between
    two flights, nor for one player."""
    seat = {"seat": 0, "handle": 9, "place": (100.0, 0.0, 30.0)}
    parked = [objects.Vehicle(n, 0, (115.5, y, 26.5), 1.0, 0.0, 0, 0.0) for n, y in ((7, 3.0), (8, 0.0), (9, -3.0))]
    w = Waits("board6", globals={27: 0}, seat=None, pool_seen=(3, 3))
    d, at = w.d, (116.0, -1.0, 26.5)
    d.vehicles = lambda reads, every=False: parked
    wingman = types.SimpleNamespace(own=at, sits=None, refused=[])
    assert not d.wingman_still_boards(0)
    d.followers = [wingman, types.SimpleNamespace(own=(110.0, 3.0, 26.5), sits=(7, 1, 0xffffffff))]
    for tick in (1000, 1400):
        car = d.s["other_car"] = d.vehicle_for_wingman(tick, {})
        assert car["handle"] == 9 and car["own"] and "seats" not in car and car["since"] == 1000, car
    assert not d.board(1410, {}, at, AHEAD) and "board" not in d.s
    assert not d.wingman_still_boards(shared_campaign.VEHICLE_WAIT)
    wingman.sits = (9, 0, 0xffffffff)
    d.s["other_car"] = d.vehicle_for_wingman(1100, {})
    assert d.s["other_car"]["handle"] == 9 and not d.wingman_still_boards(0)
    wingman.sits, wingman.refused = None, [9]
    assert d.vehicle_for_wingman(1200, {})["handle"] == 7
    wingman.refused, d.s["board"] = [], {"handle": 9}
    assert d.vehicle_for_wingman(1200, {})["handle"] == 7
    d.s.update(board=None, peek6=1210, prev_tick=1300)
    assert not d.goes_to_fly() and d.vehicle_for_wingman(1300, {}) is None
    d.s["seat"] = seat
    assert d.vehicle_for_wingman(1300, {}) and not d.friends_take(parked[1])


@check
def landing_is_run_over():
    """Off the flight's end nobody is fought and nothing turns the unit back; in the room before it both go on."""
    at = level6.LANDING
    for goal, runs in (("board6", False), ("fly6", True), ("siege6", True), (3121, True)):
        d = Waits(goal, view=(0.0, 0.0), rounds=(60, 60), energy=False,
                  actors=[(3, 125, 6, (at[0] + 2.5, at[1], at[2]), 3, 1.0)]).d
        d.o["fight"] = 1
        assert d.fight(1.0, 200, at, AHEAD) != runs, goal
        assert (d.turn_back_at(200) == 0.0) == runs, goal


@check
def siege_on_the_landing():
    """The flight counts on the landing, and the stand there until global 27; out of the seat in the room it began from,
    to a vehicle again."""
    w = Waits("fly6", globals={27: 0})
    at = (7.0, 139.0, 53.9)
    assert w.passes("fly6", at, 13010) == "on the landing"
    w.d.s["vit_now"] = (1, 1, 1.0, 0.5)
    assert w.stands("siege6", at, 13020)
    w.d.s["globals"][27] = 1
    assert "27" in w.passes("siege6", at, 13030)
    w.d.s["goal"] = level6.GOALS.index("fly6")
    assert w.wait("fly6", (114.0, 2.0, 26.5), 13040) and w.d.goal == "board6"
