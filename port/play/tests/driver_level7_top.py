"""The seventh level from the top of its core's lift on: the swinging floor and its three parts, the way down again, the
flight, and the last room."""
import math
import struct

from driver import geometry, levels, watches
from driver.levels import level6, level7, level7_top
from driver.levels.level7_top import HANGS_BY, TOP_MIDDLE
from tests.common import AHEAD, ORIGIN, Waits, a_driver, check

NORTH = (0.0, 1.0, 0.0)
SOUTH_END, EAST_PART = (-0.6, -13.4, 93.65), (13.0, 7.3, 93.65)
AFTER_TWO = ((0.989, 0.003, 0.150), (-0.016, 0.996, 0.086), (-0.150, -0.087, 0.985)), HANGS_BY     # how the floor hangs


class Objects:
    """Made-up memory with the level's own objects: {address: bytes}, and the pool that lists them."""
    POOL, FIRST, SIZE, NODES = 0x10000, 0x40000, 0x1000, 0x118

    def __init__(self, *numbers):
        """An object for each of (its script object number, its salt in the pool, or 0 for a free place, its flags: 1
        where it hangs on nothing)."""
        self.held, entries = {}, bytearray(12 * watches.POOL_SIZE)
        for i, (number, salt, flags) in enumerate(numbers):
            struct.pack_into("<HBBII", entries, 12 * i, salt, flags, 0, 0, self.FIRST + self.SIZE * i)
            self.set(i, number, (8.0, 7.0 + i, 95.0), 1.0)
        self.held[self.POOL] = bytes(entries)
        self.reads = {watches.POOL: self.POOL}

    def set(self, i, number, place, body, proof=False, second=None):
        """Object i: its number, where it is, what is left of its body, whether nothing harms it, and its second node's
        matrix: three axes and a place."""
        raw = bytearray(self.NODES + 2 * 0x34)
        raw[0x10a] = 0x80 if proof else 0
        struct.pack_into("<h", raw, 0xac, number)
        struct.pack_into("<f", raw, 0xec, body)
        struct.pack_into("<h", raw, 0x116, self.NODES)
        struct.pack_into("<3f", raw, self.NODES + 0x28, *place)
        if second:
            struct.pack_into("<13f", raw, self.NODES + 0x34, 1.0, *second)
        self.held[self.FIRST + self.SIZE * i] = bytes(raw)

    def memory(self, at, size):
        for start, raw in self.held.items():
            if start <= at and at + size <= start + len(raw):
                return raw[at - start:at - start + size]
        return None


class Top(Waits):
    """A driver on the top floor, whose walk over it only notes where it goes."""

    def __init__(self, goal, objects, **more):
        Waits.__init__(self, goal, **more)
        self.walked, self.reads, self.d.memory = [], objects.reads, objects.memory
        self.d.walk_web = self.walk_web
        self.slow_look(looks=1)

    def walk_web(self, name, place, near, seconds, tick, pos, fw):
        self.walked.append(name)
        return geometry.flat(place, pos) <= near


# ---- the floor


@check
def web_of_the_top_floor():
    """What is floor there and what is not, and the ways over it, from its middle to every blade."""
    for place, floor in (((0.1, 0.5), True), ((0.0, 9.0), False), ((0.0, -3.3), True), ((-8.7, 6.9), True),
                         ((8.7, 6.9), True), ((5.5, 6.9), False), ((20.0, 0.0), False), ((0.0, 13.0), False)):
        assert level7_top.top_floor(*place) == floor, place
    for line in level7_top.WEB:
        for a, b in zip(line, line[1:]):
            long = geometry.flat(a, b)
            assert 0.2 < long < 3.2 and abs(b[2] - a[2]) < 0.2 + 0.7 * long, (a, b)
    d = Waits("cut7").d
    for blade in level7_top.BLADES:
        way = d.web(TOP_MIDDLE, blade)
        assert way[0] == TOP_MIDDLE and geometry.flat(way[-1], blade) < 2.0 and len(way) > 3, (blade, way)
    assert d.web((7.9, 6.9, 93.6), (10.0, 5.2, 93.6)) == [(7.9, 6.7, 93.65), (10.5, 5.3, 93.65)]


@check
def objects_are_found_by_number():
    """In the pool: not one of another number, nor one that hangs on something, nor what a free place still has."""
    objects = Objects((93, 0x100, 0), (378, 0x101, 1), (5, 0x102, 1), (92, 0, 0))
    d = Top("cut7", objects).d
    got = d.named(500, objects.reads, (378, 93, 379, 92))
    assert sorted(got) == [93, 378] and got[93]["place"] == (8.0, 7.0, 95.0) and got[378]["body"] == 1.0, got
    assert d.named(520, {}, (378,)) == {}


@check
def floor_that_swings():
    """The walk over it from the south to the last part in the east, as it lies at first and after two cuts: in steps of
    14 ticks at the most, each to a place that is floor where the floor now is, and with no jump at what blocks one."""
    for swings in (False, True):
        d, _, logs = a_driver()
        d.begin_level(1.0, 100, ORIGIN, "cut7", "a check")
        if swings:
            d.s["hung7"] = AFTER_TWO
        middle = d.swung((0.0, 0.5, 92.1))
        assert geometry.flat(middle, (0.0, 0.5)) > 3.5 if swings else middle == (0.0, 0.5, 92.1), middle
        assert math.dist(d.swung(middle, True), (0.0, 0.5, 92.1)) < 0.2
        steps, jumps, push = [], [], d.push
        d.face = lambda *_: False

        def noted(pos, fw, to, ticks, tick, why, jump=False, **more):
            steps.append((to, ticks))
            jumps.append(jump)
            return push(pos, fw, to, ticks, tick, why, jump, **more)
        d.push = noted
        at, part, tick = d.swung(SOUTH_END), d.swung(EAST_PART), 3000
        while not d.walk_web("part 380", part, 1.3, 1.0, tick, at, NORTH) and tick < 9000:
            if d.s["pending"]["t0"] == tick:
                (x, y), ticks = steps[-1][0][:2], steps[-1][1]
                to = d.swung((x, y, at[2]), True)
                on_the_way = min(geometry.flat(to, q) for q in d.s["web"]["way"]) < 0.3
                assert level7_top.top_floor(*to[:2]) or on_the_way, (tick, to)
                go = min(1.0, ticks * geometry.SPEED / max(geometry.flat((x, y), at), 0.01))
                at = at[0] + go * (x - at[0]), at[1] + go * (y - at[1]), at[2]
            tick += 10
        assert tick < 9000 and len(steps) > 15 and max(ticks for _, ticks in steps) <= 14, (swings, tick, at, steps)
        assert not any("under or over" in l for l in logs), logs
        d.reset_walk()
        d.s.update(hint_fail=1, hint_i=1)
        jumps.clear()
        d.walk_web("part 378", d.swung((0.0, -14.95, 94.3)), 1.3, 1.0, tick + 100, at, NORTH)
        assert not any(jumps), jumps
        # (so on the landing under the core; on the core's own floor a jump is made)
        assert [d.brink(q) for q in ((9.9, -2.9, 13.5), (0.0, 0.7, 24.5), middle)] == [True, False, True]


# ---- the three parts


@check
def blade_is_fetched_and_a_part_is_struck():
    """Once the lift has stopped: a blade first, then to the part, and blows at it by the trigger and the button in
    turn; none while the floor swings, nor while the part is proof against harm, nor once it is cut."""
    objects = Objects((93, 0x100, 0), (378, 0x101, 1))
    w = Top("cut7", objects, globals={3: 0, 30: 0, 36: 0}, dev={372: 0.5})
    d, reads, blade = w.d, w.reads, 0xe0010004
    reads.update({watches.BLADE_TYPE: blade, watches.HELD: 0})
    d.cut7(1.0, 600, reads, (0.0, 0.5, 60.0), NORTH)
    assert w.rested.pop() and not w.walked
    d.s["dev"] = {372: 1.0}
    for n in range(8):
        d.cut7(1.0, 700 + 20 * n, reads, TOP_MIDDLE, NORTH)
    assert set(w.walked) == {"a blade"} and not w.pressed, (w.walked, w.pressed)
    d.cut7(1.0, 900, reads, d.s["blade7"], NORTH)
    assert w.presses("press x-button") == 1, w.pressed

    def cut(tick, **values):
        w.pressed.clear()
        w.walked.clear()
        d.s["globals"].update((int(n[1:]), v) for n, v in values.items())
        d.cut7(1.0, tick, reads, (8.0, 6.0, 93.65), NORTH)
        return [l.split()[2] for l in w.pressed]
    reads[watches.magazine_specs(1)[0]] = blade
    assert cut(1000) == ["y-button"] and w.walked == ["part 378"]               # (another weapon is in hand)
    reads[watches.HELD] = 1
    assert [cut(tick) for tick in (1100, 1120, 1145)] == [["right-trigger"], [], ["b-button"]]
    assert w.looks[-1] == (8.0, 7.0, 95.0)
    assert not cut(1300, g36=1) and w.rested.pop()
    objects.set(1, 378, (8.0, 8.0, 95.0), 1.0, proof=True)
    assert not cut(1350, g30=1, g36=0) and w.rested.pop()
    objects.set(1, 378, (8.0, 8.0, 95.0), 0.0)
    assert not cut(1400, g36=1) and w.rested.pop() and not w.passed             # (and no other one is there)
    assert not cut(1410, g3=1) and w.passed.pop()


@check
def blows_at_the_crew():
    """With the blade whoever stands near on the unit's own level is turned to and struck, once in 30 ticks; not
    one that flies, nor one farther off or on another level, for the blow carries the unit to its mark. A gun is
    changed for the blade first."""
    w, at = Waits("cut7", vit_now=(1, 1, 1.0, 0.5)), (0.0, 0.5, 92.1)
    w.slow_look(looks=1)
    for place in ((1.5, 0.5, 94.6), (3.0, 0.5, 92.1), (1.5, 0.5, 91.3)):
        w.d.s["actors"] = [(7, 68, 4, place, 3, 1.0)]
        assert not w.d.strike(2000, at, NORTH, True) and not w.looks, place
    w.d.s["actors"] = [(6, 69, 5, (0.5, 0.5, 94.0), 3, 1.0), (7, 68, 4, (1.5, 0.5, 92.2), 3, 1.0),
                       (8, 68, 4, (-1.9, 0.5, 92.1), 3, 1.0)]
    turned = []
    w.d.look_to = lambda place, *_: turned.append(place[:2]) or len(turned) == 1
    for tick, pulls in ((2000, 0), (2004, 1), (2008, 1), (2032, 1), (2036, 2)):
        assert w.d.strike(tick, at, NORTH, True) and w.presses("right-trigger") == pulls, (tick, w.pressed)
    assert set(turned) == {(1.5, 0.5)} and w.d.s["cutting"] == 2036, turned
    assert w.d.strike(2040, at, NORTH, False) and "y-button" in w.pressed[-1], w.pressed


@check
def parts_come_before_all_else():
    """On that floor before the stand after a set back, the way back on a low shield and the gun's fight; nor does a
    unit stand after a set back where nobody is fought."""
    d, calls = Waits("cut7").d, []
    for name in ("cut7", "restored", "shield", "fight"):
        setattr(d, name, lambda *_, name=name: calls.append(name) or True)
    d.s.update(passed=[("ride7", 1900)], max_tick=2040, restored={"tick": 2030, "n": 3}, vit_now=(1, 1, 1.0, 0.5))
    d.play(9.0, 2044, {watches.VOLUMES: level7.VOLUMES}, None, (0.0, 0.5, 92.1), NORTH)
    assert calls == ["cut7"], calls
    for goal, stands in (("core8", False), (4053, True)):
        d = Waits(goal, restored={"tick": 3000, "n": 2}, fw_seen=NORTH).d
        assert d.restored(9.0, 3010, ORIGIN) is stands and ("restored" in d.s) is stands, goal


@check
def down_from_the_top_floor():
    """To the plate, the action button at its control every 120 ticks, over once it is below; a unit on the floor, which
    hangs 2.5 lower after the third cut, is not on its way down. Whoever stands beside it is struck first."""
    objects = Objects((93, 0x100, 0), (378, 0x101, 1), (5, 0x102, 1))
    w = Top("down7", objects, globals={3: 1}, dev={372: 1.0})
    plate = level7.CORE_LIFT[:2]
    w.d.down7(1.0, 1500, w.reads, (8.0, 6.0, 93.65), NORTH)
    assert w.walked[-1] == "the plate" and not w.pressed
    w.reads.update({watches.BLADE_TYPE: 0xe0010004, watches.magazine_specs(1)[0]: 0xe0010004, watches.HELD: 1})
    w.walked.clear()
    w.d.s["actors"] = [(7, 70, 4, (8.6, 6.0, 93.65), 3, 1.0)]
    w.d.down7(1.0, 1540, w.reads, (8.0, 6.0, 93.65), NORTH)
    assert w.presses("press right-trigger") == 1 and not w.walked, (w.pressed, w.walked)
    w.d.s["actors"] = []
    for tick, presses in ((1600, 1), (1660, 1), (1730, 2)):
        w.d.down7(1.0, tick, w.reads, plate + (92.1,), NORTH)
        assert w.presses("press x-button") == presses, (tick, w.pressed)
    w.rested.clear()
    w.d.down7(1.0, 1790, w.reads, (0.0, 0.5, 88.0), NORTH)
    assert w.rested.pop() and w.presses("press x-button") == 2
    objects.set(2, 393, HANGS_BY, 1.0, second=(1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 112.3))
    w.d.s.pop("named")
    w.d.down7(1.0, 1795, w.reads, (9.5, -3.3, 89.6), NORTH)
    assert w.walked[-1] == "the plate" and not w.rested, (w.walked, w.rested)
    assert abs(w.d.swung((0.0, 0.5, 92.1))[2] - 89.6) < 0.01
    w.d.s.pop("hung7")
    w.d.down7(1.0, 1800, w.reads, (0.0, 0.5, 34.9), NORTH)
    assert w.passed.pop()


# ---- the core once more, and the flight


@check
def core_once_more():
    """To its north door, whoever is there; the drop behind it is taken from the brink; and out of the vehicle by the A
    button, and into the hall."""
    w = Waits("core8", threads={278: "f1"}, actors=[(5, 0, 6, (3.0, 3.0, 25.0), 2, 1.0)])
    pushed = []
    w.d.push, w.d.hunt = lambda pos, fw, to, *_, **__: pushed.append(to), lambda *_: False
    assert w.stands("core8", (-4.4, 0.4, 25.0), 2000)
    assert w.passes("core8", level7.CORE_INSIDE, 2100) and w.passes("core8", (1.4, 13.4, 25.0), 2200)
    assert w.stands("fall7", (0.1, 12.0, 25.0), 5000) and not pushed
    assert w.wait("fall7", (0.1, 14.7, 25.0), 5100) and pushed.pop()[1] > 15.0 and not w.stood
    assert w.passes("fall7", (0.1, 15.5, 15.0), 5200)
    w.d.s.update(passed=[("fly7", 5300)], seat=5)
    w.pressed.clear()
    assert w.wait("land7", (110.0, 0.0, 27.4), 5400) and not w.passed and w.pressed == ["+0 press a-button 4t"]
    w.d.s["seat"] = None
    assert w.passes("land7", (114.7, -8.2, 26.5), 5420)


@check
def down_the_cores_ramp():
    """On the floor above that door nothing is waited for: down the ramp and off its side, by the lead's places in turn,
    on a made-up floor: the ramp from 30.0 down to 28.65, nothing past its inner side, and the lower floor there."""
    d, _, _ = a_driver()
    d.begin_level(1.0, 100, ORIGIN, "core8", "a check")
    core8, down = level7.GOALS.index("core8"), level6.START[2]
    lead, rests = levels.LEADS["core8"][0][0], []
    d.rest = lambda *_: rests.append(1)
    assert 5.0 < lead[0][2] + down - level7.CORE_INSIDE[2] < 6.0 and \
            abs(lead[-1][2] + down - level7.CORE_INSIDE[2]) < 0.6
    here, facing, tick, off = (0.19, 7.46, 30.01), NORTH, 2000, None
    while tick < 6000 and d.s["goal"] == core8:
        d.s.pop("pending", None)
        assert d.goal7(1.0, tick, {}, here, facing, "core8")
        went = d.s.get("pending")
        if went and went["why"] != "look":
            x, y = went["target"][:2]
            low = here[2] < 26.0 or y < 5.95
            off = off or (here if low else None)
            here = (x, y, 24.7 if low else 28.65 + (min(max(y, 6.05), 6.9) - 6.05) / 0.85 * 1.35)
        else:                                           # (the view first: turned here as the push asks)
            i = d.s.get("hint_i", 9)
            to = lead[i] if i < len(lead) else level7.CORE_INSIDE
            way = geometry.heading(here, to)
            facing = (math.cos(way), math.sin(way), 0.0)
        tick += 100
    assert d.s["goal"] > core8 and not rests and off and math.dist(off[:2], lead[1][:2]) < 0.7, (here, tick, off, rests)
    d.stand_at("core8", (0.1, 7.5, level7.CORE_INSIDE[2] - down), 1.0, 9000, (0.19, 7.46, 24.5), NORTH, 1.0, 1.5)
    assert rests, "on the door's own floor the stand is a stand"


@check
def landing_under_the_core():
    """Each place of its known ways is on it, with 0.2 to spare; and a fight's step ends on it, not over its inner
    side."""
    near = [(i, j) for i in (-0.2, 0.0, 0.2) for j in (-0.2, 0.0, 0.2)]
    for goal in (4050, 4051, 4053):
        for x, y, z in levels.WAYS[goal]:
            assert z < 11.0 or any(level7.under_core(x + i, y + j) for i, j in near), (goal, x, y)
    for place, on in (((6.72, -4.19), False), ((-1.24, 6.31), False), ((7.9, -5.1), True)):
        assert bool(level7.under_core(*place)) == on, place
    d = Waits(4051).d
    assert d.footing((7.2, -4.8, 13.4), math.radians(-45), 0.6)
    assert not d.footing((7.2, -4.8, 13.4), math.radians(135), 0.6)


@check
def flight_of_the_seventh_level():
    """From the seat on along its places, the nose on the next one, and over in the hall's volume; back a place once the
    vehicle has stood twice."""
    d, _, logs = a_driver()
    d.begin_level(1.0, 100, ORIGIN, "scene7", "a check")
    sent = []
    d.send_timed = lambda lines, *_: sent.extend(l for _, l in lines)
    d.s.update(seat={"handle": 9, "seat": 0}, view=(0.0, 0.0), fw_seen=AHEAD, globals={})
    at = (-0.5, -18.2, 12.0)
    for k in range(400):
        d.fly(1.0, 6000 + 10 * k, at)
        if d.goal == "land7":
            break
        to = level7.FLIGHT[d.s["fly"]["i"]]
        far = math.dist(at, to)
        at = tuple(a + min(1.5, far) * (b - a) / max(far, 0.1) for a, b in zip(at, to))
        d.s["view"] = (geometry.bearing(at, to), 0.0)
    assert d.goal == "land7" and at[0] > 104.0 and any("stick left 0 1.00" in l for l in sent), (k, at)
    d.s["goal"] = level7.GOALS.index("fly7")
    logs.clear()
    d.fly(1.0, 11000, (100.0, 0.0, 41.0))
    for tick in range(11010, 11400, 10):
        d.fly(1.0, tick, (100.0, 0.0, 41.0))
        if d.s["fly"].get("away"):
            break
    assert d.s["fly"]["away"] > tick and "\n".join(logs).count("it stands at") == 2, (tick, logs)


@check
def place_ahead_on_a_line():
    """So far ahead of the unit on the line that is flown, wherever the unit is, and over a place
    onto the next stretch."""
    d, line = Waits("fly7").d, ((0.0, 0.0, 0.0), (10.0, 0.0, 0.0), (10.0, 10.0, 0.0))
    for i, at, to in ((1, (2.0, 0.0, 5.0), (6.0, 0.0, 0.0)), (1, (8.0, 0.0, 5.0), (10.0, 2.0, 0.0)),
                      (2, (10.0, 9.0, 0.0), (10.0, 10.0, 0.0))):
        assert math.dist(d.along(line, i, at, 4.0), to) < 0.01, (i, at, to)


# ---- the last room


@check
def last_room():
    """Its scenes are skipped once nobody has been near for 300 ticks, and the level's end is seen by the next one's
    volumes, whose play begins by itself."""
    w = Waits("boss7", since=5900)
    w.d.hunt = lambda *_: False
    for tick, there, presses in ((6000, True, 0), (6200, False, 0), (6310, False, 1), (6400, False, 1),
                                 (6470, False, 2)):
        w.d.s["actors"] = [(5, 0, 6, (130.0, 1.0, 40.0), 2, 1.0)] * there
        assert w.wait("boss7", (126.0, 0.1, 40.0), tick) and not w.passed and w.presses("a-button") == presses, tick
    d, _, logs = a_driver()
    d.begin_level(1.0, 5800, ORIGIN, "boss7", "a check")
    d.sample(9000.0, 5, {watches.VOLUMES: 121, watches.PLACE: struct.pack("<3f", 1.0, 2.0, 3.0),
                         watches.FACING: struct.pack("<3f", *AHEAD)})
    assert d.goal == 5008 and "goal boss7 done" in logs[-2] and "the eighth level's play begins" in logs[-1], logs[-4:]


@check
def one_of_three_that_counts():
    """Of three as strong as each other the one that the room's script waits for, though the others are nearer; the
    others once it is gone; and all alike before any other goal."""
    three = [(1, 137, 6, (127.0, 0.1, 40.0), 3, 2.0), (2, 136, 6, (128.0, 0.1, 40.0), 3, 2.0),
             (3, 135, 6, (131.0, 0.1, 43.0), 3, 2.0)]
    at = (126.0, 0.1, 40.0)
    for who, them, wanted in ((3, three, three[2:]), (1, three[:2], three[:2])):
        w = Waits("boss7", actors=them)
        assert w.d.wanted(them) == wanted, who
        assert w.d.hunt(1.0, 7000, at, AHEAD, 40.0) and "to the enemy %d (squad" % who in "".join(w.logs), (who, w.logs)
        assert w.d.fight(1.0, 7000, at, AHEAD) and w.d.s["fight"]["target"] == who, (who, w.d.s["fight"])
    assert Waits(4083).d.wanted(three) == three
