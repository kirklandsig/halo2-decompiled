"""port/winplay/tests/test_rule_flight.py: driver_rules/flight.py and last_fight.py: over the shore to the landing, and the
fight on the round floor."""

import math

from winplay.driver_rules import flight, last_fight, with_rules
from winplay.driver_rules.flight import Flight
from winplay.driver_rules.last_fight import LastFight
from winplay.tests.support import check, put_back


class ShoreWorld:
    """A made-up shore: a unit on foot, vehicles beside it (one driven, one that rolls, one that cannot fly, one free farther
    off), and in the air a vehicle that goes where the view points, climbs a little by itself, more so when it is slow, and
    stops at the ground, at the landing's floor and at the rock behind it."""
    TO = (19.6, 149.4, 23.1)

    def __init__(self, climb=0.01, start=(172.0, -38.0, 13.0)):
        self.climb, self.at, self.view_at = climb, list(start), [90.0, 0.0]
        self.flyer, self.head = [162.0, 7.0, 13.0], 1.0
        self.tick, self.seated, self.stick, self.turn, self.presses, self.lines, self.over = 0, False, 0.0, (0.0, 0.0), [], [], set()

        class Own:
            """What the two rules find of the driver, and what they call."""
            goals, o = property(lambda d: self.later.LEVELS[81]["goals"]), {"fight_range": 9.0, "fight_near": 4.0}

            def rides(d, every=False):
                return {}

            def by_road(d, pos):
                return False

            def unwanted(d, tick, reads, pos):
                self.lines.append("unwanted")
                return True

            def later_walk(d, seconds, tick, reads, pos, fw, goal):
                self.lines.append("walk %s" % (goal,))

            def later_ground(d, tick, reads, pos):
                pass

            def fight(d, seconds, tick, pos, fw, stand=False):
                self.lines.append("fight")
                return math.dist(d.s["actors"][0][3], pos) <= d.o["fight_near"]

            def shield(d, seconds, tick, pos, fw):
                return True

            def hidden(d, a, far, tick):
                return True

            def restored(d, seconds, tick, pos):
                return bool(d.s.get("restored"))

            def look_at(d, place, pos, fw, tick, most=12.0):
                return False

            def vehicles(d, reads, every=False):
                got = [(1, 0, (171.0, -36.0, 13.0), 1.0, 0.0, 1, 0.0), (2, 0, (170.0, -39.0, 13.0), 1.0, 0.4, 0, 0.0),
                       (3, 5, (173.0, -37.0, 13.0), 1.0, 0.0, 0, 0.0),
                       (4, 0, tuple(self.flyer), 1.0, 0.0, int(self.seated), self.head)]
                return [v for v in got if v[1] in d.rides(every) and (every or not v[5])]

            def later_go(d, seconds, tick, reads, pos, fw, key, to):
                self.step(to["point"], 0.066 * 4, to["near"])

            def push(d, pos, fw, target, ticks, tick, why, jump=False, pace=1.0):
                self.step(target, 0.066 * ticks, 0.05)

            def later_hunt(d, seconds, tick, reads, pos, fw, reach=60.0):
                return False

            def look_to(d, place, pos, fw, tick, most=5.0):
                return False

            def passed(d, seconds, tick, pos, note):
                self.lines.append("passed: " + note)
                d.s["goal"] += 1

            def send(d, lines):
                self.dropped = "+0 drop" in lines
                self.presses += [self.tick] if any("press x-button" in l for l in lines) else []

            def send_timed(d, lines, pace, f):
                for _, line in lines:
                    if line.startswith("stick left") and line != "stick left 0 0":
                        self.stick = float(line.split()[3])
                    elif line.startswith("stick right") and line != "stick right 0 0":
                        self.turn = tuple(float(v) for v in line.split()[2:])

            def box_of(d, reads, n):
                return {80: ((74.0, 164.0), (23.5, 55.0), (-8.0, 69.0)), 67: ((-150.0, 144.0), (0.0, 392.0), (-15.0, 69.0)),
                        64: ((15.8, 32.0), (127.0, 163.0), (21.4, 42.0))}[n]

            def inside_of(d, pos, b):
                return all(low <= x <= high for x, (low, high) in zip(pos, b))

            def log(d, text):
                self.lines.append(text)
            flat = staticmethod(lambda a, b: math.hypot(a[0] - b[0], a[1] - b[1]))
            where = staticmethod(lambda p: "(%.1f %.1f %.1f)" % tuple(p))
            running_pace = staticmethod(lambda: 30.0)
            look_held = (0.0, 0.0)
            look = type("L", (), {"push": staticmethod(lambda ex, ey, least, held: ((ex, ey), least)),
                                  "stick": staticmethod(lambda x, y: (x, y))})
            later_stop = reset_walk = fight_end = view = lambda d, *a: None

            @staticmethod
            def along(way, i, pos, ahead):
                a, b = way[max(0, i - 1)], way[i]
                long = math.dist(a, b) or 1.0
                t = max(0.0, min(long, sum((p - q) * (e - q) for p, q, e in zip(pos, a, b)) / long)) + ahead
                t = min(t, long) / long
                return tuple(q + t * (e - q) for q, e in zip(a, b))
        steps = (("wait", ("ticks", 1)),)
        self.later = type("later", (), {"LEVELS": {81: {"goals": (12058, 12045, 12080, 12067, 12068, 12043, 12064, "over15"),
                                                        "waits": {"over15": steps, "last15": (
                                                            ("stand", (-26.0, 197.0, 25.5), ("global", 20)),)}}}, "ALL_GOALS": ()})
        self.plain, self.driver = Own, with_rules(Own, {"later": self.later}, (Flight, LastFight))
        self.d = self.driver()
        self.d.now, self.d.s = 0.0, {"later": 81, "play": 0.0, "goal": 2, "fw_seen": (0.0, 1.0, 0.0)}

    def step(self, to, far, near):
        d = math.hypot(to[0] - self.at[0], to[1] - self.at[1])
        k = min(1.0, max(0.0, d - near) / d, far / d) if d > 1e-6 else 0.0
        for i in (0, 1):
            self.at[i] += k * (to[i] - self.at[i])

    def one(self):
        """Four ticks of it."""
        d, pressed = self.d, len(self.presses)
        self.tick += 4
        d.now = self.tick / 30.0
        yaw, pitch = (math.radians(v) for v in self.view_at)
        d.s["view"] = tuple(self.view_at)
        d.s["seat"] = {"seat": 0, "handle": 4} if self.seated else None
        pos = tuple(self.flyer if self.seated else self.at)
        self.stick, self.turn = 0.0, (0.0, 0.0)
        if self.seated:
            d.unwanted(self.tick, {}, pos)
            self.view_at[0] += max(-14.0, min(14.0, -self.turn[0]))
            self.view_at[1] += max(-8.0, min(8.0, self.turn[1]))
            old = list(self.flyer)
            for i, v in enumerate((math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch))):
                self.flyer[i] += 4 * 0.42 * self.stick * v
            self.flyer[2] += 4 * self.climb * (2.0 - abs(self.stick))
            x, y, z = self.flyer
            floor = 23.4 if 15.0 <= x <= 22.0 and 147.0 <= y <= 155.0 else 12.6 if y < 20.0 else -1.0
            if y > 155.0 or 15.0 <= x <= 22.0 and 147.0 <= y and old[2] < 23.0 or z > 60.0:
                self.flyer = old
            self.flyer[2] = max(self.flyer[2], floor)
        else:
            d.later_walk(d.now, self.tick, {}, pos, (0.0, 1.0, 0.0), d.goals[d.s["goal"]])
        if len(self.presses) > pressed:
            if self.seated:
                self.seated, self.at = False, [self.flyer[0], self.flyer[1], self.flyer[2] - 0.3]
            else:
                mark, around = flight.spots(self.flyer, self.head)
                self.seated = min(math.dist(self.at[:2], p) for p in around) < 0.4

    def run(self, most):
        while self.tick < most and self.d.goals[self.d.s["goal"]] == flight.GOAL:
            self.one()
        return self.d.goals[self.d.s["goal"]]


@check
def driven_flight():
    """The flight's goal takes the place of the volumes that nobody can walk to, once and only in a driver that has them; the
    unit passes over the vehicles it cannot take, gets into the free one, flies it over both volumes and gets out on the
    landing. A vehicle that climbs is held on its way by what it has been off it."""
    world = ShoreWorld()
    level = world.later.LEVELS[81]
    assert level["goals"] == (12058, 12045, "air15", 12064, "over15") and "air15" in level["waits"], level
    assert world.later.ALL_GOALS == level["goals"]
    assert with_rules(world.driver, {"later": world.later}, (Flight, LastFight)) is world.driver, "added twice"
    fresh, before = with_rules(world.plain, {"later": world.later}, (Flight, LastFight)), level["goals"]
    assert issubclass(fresh, LastFight) and level["goals"] == before, "its goals put in twice"
    down, fight = level["waits"]["last15"]
    assert down[1][0] == "below" and fight[-1] == ("global", 20), (down, fight)
    for other in ({}, {"LEVELS": {81: {"goals": (12045, "fly15", 12064), "waits": {}}}}):
        assert with_rules(object, {"later": type("m", (), other)}, (Flight,)) is object
        assert not Flight.begin({"later": type("m", (), other)}), "added to a driver that has no such stretch"
    assert world.run(9000) == 12064, (world.tick, world.at, world.flyer, world.lines[-6:])
    text = "\n".join(world.lines)
    assert "in volume 80" in text and "in volume 67" in text and "on the landing in volume 64" in text, text[-900:]
    assert math.dist(world.at, world.TO) < 3.0 and len(world.presses) == 2, (world.at, world.presses)
    assert "unwanted" not in world.lines and "that nobody sits in, at (162.0 7.0 13.0)" in text, text[:900]
    took = world.tick
    # one that climbs by itself all the way, and the same with the height never made good
    held, loose, high = ShoreWorld(0.06), ShoreWorld(0.06), []
    with put_back():
        for w, sag in ((held, flight.SAG), (loose, 0.0)):
            flight.SAG, off = sag, []
            while w.tick < 9000 and w.d.goals[w.d.s["goal"]] == flight.GOAL:
                w.one()
                if w.seated and w.d.s.get("air") and 1 < w.d.s["air"]["i"] < len(flight.WAY) - 2:
                    off.append(w.flyer[2] - w.d.along(flight.WAY, w.d.s["air"]["i"], w.flyer, 0.0)[2])
            high.append(sum(off[len(off) // 2:]) / max(1, len(off) - len(off) // 2))
    assert held.d.goals[held.d.s["goal"]] == 12064 and high[0] < 0.6 * high[1], high
    # the last hall's guards: not beaten before they have come, nor while one is left, nor at once when none is read
    s, got = {"later_step": {"guards15": (0, 5)}, "actors": []}, []
    for tick, step, left in ((10, 0, ()), (400, 0, ()), (410, 1, (91, 26)), (900, 1, (92,)), (910, 1, (26,)), (1139, 1, ()),
                             (1141, 1, ()), (300, 1, ()), (539, 1, ()), (541, 1, ())):
        s["later_step"]["guards15"], s["actors"] = (step, 5), [(0, squad, 7, (0.0, 0.0, 0.0)) for squad in left]
        got.append(last_fight.beaten(s, tick))
    assert got == [False] * 6 + [True, False, False, True], got
    # another goal, and another kind of vehicle's seat, are the driver's own
    world.d.later_walk(0.0, 1, {}, (0.0, 0.0, 0.0), (0.0, 1.0, 0.0), 12064)
    world.d.s["seat"] = {"seat": 0, "handle": 4}
    world.d.unwanted(1, {}, (0.0, 0.0, 0.0))
    assert world.lines[-2:] == ["walk 12064", "unwanted"], world.lines[-2:]
    # set down on the shore half way: the same vehicle again, and on from there
    again = ShoreWorld(start=(40.0, 118.0, 0.0))
    again.flyer = [44.0, 120.0, 1.0]
    assert again.run(9000) == 12064, (again.tick, again.flyer, again.lines[-6:])
    return "over the shore in %d ticks, from half way in %d; a vehicle that climbs %.1f over its way, not %.1f" % (
        took, again.tick, high[0], high[1])


@check
def driven_last_fight():
    """On the round floor the unit keeps on the outer ring and away from an opponent that runs after it, fires only in the
    window the scripts count down and not at arm's length, and leaves all else to the driver: another goal, the ledge above,
    and the floor once the opponent is gone."""
    world = ShoreWorld(start=(-19.5, 196.5, 21.0))
    d, s = world.d, world.d.s
    world.later.LEVELS[81]["goals"] += (last_fight.HALL,)
    s["goal"], s["ex"], foe = len(d.goals) - 1, {"g3": 0, "g15": 0, "g20": 0}, [-25.5, 197.0, 21.0]
    near, out, fired, should = [], [], [], []
    d.push = lambda pos, fw, to, ticks, tick, why, **more: world.dropped and world.step(
        to, 0.066 * (ticks if more.get("jump") else min(ticks, 12)), 0.05)      # (a sample's length of it, but for a jump)

    def one(tick):
        s["actors"] = [(0, last_fight.CHIEF, 7, tuple(foe))]
        pos = tuple(world.at)
        assert not d.shield(0.0, tick, pos, (0.0, 1.0)), "the driver's own way back is used"
        if d.fight(0.0, tick, pos, (0.0, 1.0)):
            fired.append(tick)
        else:
            d.later_walk(0.0, tick, {}, pos, (0.0, 1.0, 0.0), last_fight.HALL)
    for tick in range(0, 3000, 12):
        s["ex"]["g3"], s["ex"]["g15"] = 40 if 1500 <= tick < 1560 or 2400 <= tick < 2460 else 0, int(tick >= 2436)
        gap = math.dist(foe[:2], world.at[:2])
        should += [tick] if s["ex"]["g3"] and not s["ex"]["g15"] and gap >= last_fight.TOUCH else []
        one(tick)
        gap = math.dist(foe[:2], world.at[:2])
        for k in (0, 1):
            foe[k] += (world.at[k] - foe[k]) / max(gap, 0.01) * min(gap, 0.05 * 12)
        near += [gap] if tick < 1500 or 1700 < tick < 2400 else []
        out.append(math.hypot(world.at[0] - last_fight.MIDDLE[0], world.at[1] - last_fight.MIDDLE[1]))
    assert fired == should and len(fired) >= 3, (fired, should)
    assert min(near) > 2.5 and 8.4 < min(out) and max(out) < 11.0, (min(near), min(out), max(out))
    # on the unit's own radius, a little to either side of it in turn: the way round is kept
    ways, way = [], 0.0
    for k in range(6):
        place, way, _ = last_fight.round_to(last_fight.ring_place(40.0), (-29.0 + 5.0 * math.cos(math.radians(40 + (-1) ** k)),
                                                               198.0 + 5.0 * math.sin(math.radians(40 + (-1) ** k)), 21.0), True, way)
        ways.append(way)
    assert len(set(ways)) == 1 and last_fight.round_to(last_fight.ring_place(40.0), last_fight.ring_place(70.0), True, 1.0)[1] == -1.0, ways
    # a shot through an opening, over the wall, past a pillar and along the ring; and where to wait
    gate, shut = last_fight.ring_place(31.0), last_fight.ring_place(0.0)
    assert last_fight.clear(gate, (-25.5, 199.5, 21.0)) and not last_fight.clear(shut, (-24.0, 198.0, 21.0))
    assert not last_fight.clear(last_fight.ring_place(50.0), gate) and last_fight.clear(last_fight.ring_place(60.0), last_fight.ring_place(80.0))
    assert last_fight.post(shut, (-26.0, 205.0, 21.0)) == last_fight.ring_place(301.0) and last_fight.post(shut, (-29.0, 190.0, 21.0)) == gate
    # all the way round, either way, with a jump at each of the four blocks before the unit is at it, and only there
    for side in (1.0, -1.0):
        at, jumps = 0.0, []
        for k in range(200):
            to, way, over = last_fight.round_to(last_fight.ring_place(at), last_fight.ring_place(at - side * 60.0), True, side)
            assert way == side, (at, way)
            jumps += [at % 90.0] if over else []
            went = ((math.degrees(math.atan2(to[1] - 198.0, to[0] + 29.0)) - at) * side + 180.0) % 360.0 - 180.0
            assert went > 0.0, (at, to)
            at += side * (went if over else min(went, 4.0))
        assert abs(at) > 700.0 and len(jumps) >= 7 and all(3.0 < (40.0 - j) * side % 90.0 < 13.1 for j in jumps), (at, jumps)
    # at the wall's foot, out from it first
    out_first = last_fight.round_to(last_fight.ring_place(0.0, 8.75), last_fight.ring_place(-30.0), True, 1.0)[0]
    assert out_first[0] - last_fight.ring_place(0.0, 8.75)[0] > abs(out_first[1] - 198.0), out_first
    # far from the opponent, a block before the opening it waits at: over it, not against it
    world.at[:], s["ex"], jumped, foe[:] = list(last_fight.ring_place(-46.0)), {"g3": 0, "g15": 0, "g20": 0}, [], [-35.0, 206.0, 21.0]
    d.push = lambda pos, fw, to, ticks, tick, why, **more: jumped.append((bool(more.get("jump")), to))
    s["leaping"] = 0
    one(5000)
    assert len(jumped) == 1 and jumped[0][0] and math.dist(jumped[0][1], last_fight.ring_place(-63.0)) < 0.1, jumped
    # one that stands still far off is drawn out: the unit waits at an opening first, then goes nearer
    for k in ("ring_at", "round", "later_moves", "stood"):
        s.pop(k, None)
    world.at[:], foe[:], jumped[:], s["leaping"] = list(last_fight.ring_place(-59.0)), [-35.0, 206.0, 21.0], [], 0
    one(5400), one(5400 + last_fight.STILL - 1)
    assert not jumped, jumped
    one(5401 + last_fight.STILL)
    assert len(jumped) == 1 and math.dist(jumped[0][1][:2], foe[:2]) < math.dist(world.at[:2], foe[:2]), jumped
    # held by something the mesh does not show: two jumps at it, then the other way round
    for k in ("ring_at", "round", "later_moves"):
        s.pop(k, None)
    world.at[:], foe[:], jumped[:], s["leaping"] = list(last_fight.ring_place(-108.0)), list(last_fight.ring_place(-75.0, 6.0)), [], 0
    for tick in range(6000, 6240, 12):
        one(tick)
    ways = [(leap, math.copysign(1.0, (math.degrees(math.atan2(to[1] - 198.0, to[0] + 29.0)) + 108.0 + 180.0) % 360.0 - 180.0))
            for leap, to in jumped]
    held = ways.index((False, 1.0))
    assert [leap for leap, _ in ways[:held]].count(True) == 2 and all(way == -1.0 for _, way in ways[:held]), ways
    # the opponent gone, or the scripts' word that it is beaten: the driver's own walk
    for left, beaten in ((), 0), (((0, last_fight.CHIEF, 7, tuple(foe)),), 1):
        s["actors"], s["ex"]["g20"], world.lines[:] = list(left), beaten, []
        d.later_walk(0.0, 3000, {}, tuple(world.at), (0.0, 1.0, 0.0), last_fight.HALL)
        assert world.lines == ["walk last15"], world.lines
    # above the floor, and at another goal, the driver fights as it does; no stand by the guards after a set back
    s["actors"], s["ex"]["g20"] = [(0, last_fight.CHIEF, 7, tuple(foe))], 0
    foe[:] = [-14.0, 197.0, 22.7]
    s["actors"] = [(0, last_fight.CHIEF, 7, tuple(foe))]
    assert d.o["fight_near"] == 4.0 and d.fight(0.0, 1, (-11.0, 197.0, 22.7), (0.0, 1.0)) and d.shield(0.0, 1, (-11.0, 197.0, 22.7), (0.0, 1.0))
    s["restored"] = {"tick": 0, "n": 2}
    assert d.restored(0.0, 1, (-7.0, 196.0, 22.7)), "it stands at any other goal"
    world.later.LEVELS[81]["goals"] += (last_fight.DOOR,)
    s["goal"] += 1
    assert not d.restored(0.0, 1, (-7.0, 196.0, 22.7)) and "restored" not in s, "it stood by the guards"
    s["actors"] = [(0, 104, 7, (-9.0, 196.0, 22.7))]
    assert not d.fight(0.0, 1, (-7.0, 196.0, 22.7), (0.0, 1.0)) and not d.shield(0.0, 1, (-7.0, 196.0, 22.7), (0.0, 1.0))
    assert d.shield(0.0, 1, (-2.0, 196.0, 23.1), (0.0, 1.0)), "past the ledge the driver is its own again"
    return "never nearer than %.1f to an opponent that ran after it, %.1f to %.1f from the middle; %d samples of fire" % (
        min(near), min(out), max(out), len(fired))
