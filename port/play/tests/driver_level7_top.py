"""Test the driver from the top of the seventh level's core lift through the last room.
Start with Objects for simulated game memory and Top for a driver that records walking destinations.
The tests cover the swinging floor, the three parts to cut, the descent, the flight and the last room."""
import math
import struct

from driver import geometry, levels, watches
from driver.enemies import Actor
from driver.levels import level6, level7, level7_top
from driver.levels.level7_top import HANGS_BY, TOP_MIDDLE
from driver.objects import POOL_HEADER, POSITION_SIZE
from driver.watches import Vitality
from tests.common import AHEAD, ORIGIN, Waits, check, driver_at_goal
from tests.driver_level7 import CORE_LIFT_DEVICE
from tests.driver_levels import level_reads
from tests.worlds import read_memory_range

# Script object numbers in these checks: 378, 379 and 380 are the parts to cut, 93, 92 and 91 their marks,
# 392 is the floor and 393 the floor after the third cut.

# Level script globals used by cut7.
FLOOR_SWINGING, PARTS_VULNERABLE, ALL_PARTS_CUT = 36, 30, 3
NORTH = (0.0, 1.0, 0.0)
SOUTH_END, EAST_PART = (-0.6, -13.4, 93.65), (13.0, 7.3, 93.65)
AFTER_TWO = geometry.Axes((0.989, 0.003, 0.150), (-0.016, 0.996, 0.086), (-0.150, -0.087, 0.985), HANGS_BY)     # how the floor hangs


class Objects:
    """Made-up memory with the level's own objects: {address: bytes}, and the pool that lists them."""
    POOL, FIRST, SIZE, NODES = 0x10000, 0x40000, 0x1000, watches.OBJECT_PREFIX_SIZE
    BODY = level7_top.VITALITY_OFFSET + struct.calcsize("<2f")  # after maximum body and shield
    NODE = struct.Struct("<13f")
    NODE_POSITION = NODE.size - POSITION_SIZE  # after scale and three axes

    def __init__(self, *numbers):
        """Build one pool entry for each tuple of script object number, salt and flags.
        The salt identifies the occupant of a slot. Zero marks a free slot.
        Use flag 1 for an active object and 0 for an inactive object."""
        self.held, entries = {}, bytearray(POOL_HEADER.size * watches.POOL_SIZE)
        for i, (number, salt, flags) in enumerate(numbers):
            POOL_HEADER.pack_into(entries, POOL_HEADER.size * i, salt, flags, 0, 0, self.FIRST + self.SIZE * i)
            self.set(i, number, (8.0, 7.0 + i, 95.0), 1.0)
        self.held[self.POOL] = bytes(entries)
        self.reads = {watches.POOL: self.POOL}

    def set(self, i, number, place, body, proof=False, second=None):
        """Object i: its number, where it is, what is left of its body, whether nothing harms it, and its second node's
        matrix: three axes and a place."""
        raw = bytearray(self.NODES + 2 * self.NODE.size)
        raw[level7_top.DAMAGE_FLAGS] = level7_top.INVULNERABLE if proof else 0
        struct.pack_into("<h", raw, level7_top.SCRIPT_NUMBER, number)
        struct.pack_into("<f", raw, self.BODY, body)
        struct.pack_into("<h", raw, watches.NODE_OFFSET, self.NODES)
        struct.pack_into("<3f", raw, self.NODES + self.NODE_POSITION, *place)
        if second:
            self.NODE.pack_into(raw, self.NODES + self.NODE.size, 1.0, *second)
        self.held[self.FIRST + self.SIZE * i] = bytes(raw)

    def memory(self, at, size):
        return read_memory_range(self.held.items(), at, size)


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
def parts_are_cut_from_outside():
    """Check that a route reaches each stand on the floor, 0.8 to 1.1 units from the part horizontally.
    Assume the part jumps 0.9 units toward the center. From that point the direction to the stand
    must be less than 60 degrees from straight out toward the wall."""
    d = Waits("cut7").d
    for part, (x, y) in ((378, (0.0, -14.95)), (379, (-12.95, 7.48)), (380, (12.95, 7.48))):
        scale = 1 - 0.9 / math.hypot(x, y)
        out, jumped = math.atan2(y, x), (x * scale, y * scale)
        for stand in level7_top.STANDS[part]:
            assert 0.8 < geometry.flat(stand, (x, y)) < 1.1 and level7_top.top_floor(*stand[:2]), stand
            assert math.cos(geometry.heading(jumped, stand) - out) > 0.5, stand
            assert d.web(TOP_MIDDLE, stand)[-1] == stand, stand


@check
def objects_are_found_by_number():
    """The driver finds objects in the pool by their script numbers. It includes inactive objects and ignores
    other numbers and the contents of free slots."""
    objects = Objects((93, 0x100, 0), (378, 0x101, 1), (5, 0x102, 1), (92, 0, 0))
    d = Top("cut7", objects).d
    got = d.named(500, objects.reads, (378, 93, 379, 92))
    assert sorted(got) == [93, 378] and got[93]["place"] == (8.0, 7.0, 95.0) and got[378]["body"] == 1.0, got
    assert d.named(520, {}, (378,)) == {}
    # A cached slot can change owners between scans. The next scan picks up the new number.
    objects.set(0, 379, (1.0, 2.0, 3.0), 0.5, proof=True)
    assert sorted(d.named(559, objects.reads, (378, 93, 379, 92))) == [378]
    got = d.named(560, objects.reads, (378, 93, 379, 92))
    assert got[379] == {"place": (1.0, 2.0, 3.0), "body": 0.5, "proof": True}
    objects.held[objects.FIRST] = objects.held[objects.FIRST][:objects.NODES]
    assert d.named(561, objects.reads, (379,))[379]["place"] == ORIGIN


@check
def floor_that_swings():
    """Check the walk from the south end to the last part in the east, before any cuts and after two cuts.
    Each step takes at most 14 ticks. Its destination must lie on the floor in its current position
    or within 0.3 units of a route point. The unit does not jump when something blocks its way."""
    for swings in (False, True):
        d, _, logs = driver_at_goal("cut7")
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
        # Start the new route, then stay put until the first push has failed.
        at = middle
        target = d.swung((0.0, -14.95, 94.3))
        d.walk_web("part 378", target, 1.3, 1.0, tick, at, NORTH)
        jumps.clear()
        d.walk_web("part 378", target, 1.3, 1.0, tick + 100, at, NORTH)
        assert d.s.get("known_fails") and jumps and not any(jumps), jumps
        # (the landing under the core also counts as a brink, but the core's own floor does not)
        assert [d.brink(q) for q in ((9.9, -2.9, 13.5), (0.0, 0.7, 24.5), middle)] == [True, False, True]


# ---- the three parts


@check
def blade_is_fetched_and_a_part_is_struck():
    """Check that the unit seeks a blade once the lift reads at least 0.94 at the top floor.
    It alternates trigger and button blows at the part.
    The driver waits while the floor swings (global 36 set and global 30 clear) or the part cannot take damage.
    It stops striking a cut part. Global 3 tells it that all three cuts are complete."""
    objects, mark = Objects((93, 0x100, 0), (378, 0x101, 1)), (0.0, -15.0, 94.5)
    objects.set(0, 93, mark, 0.0)
    flags = {ALL_PARTS_CUT: 0, PARTS_VULNERABLE: 0, FLOOR_SWINGING: 0}
    w = Top("cut7", objects, globals=flags, devices={CORE_LIFT_DEVICE: 0.5})
    d, reads = w.d, w.reads
    d.cut7(1.0, 600, reads, (0.0, 0.5, 60.0), NORTH)
    assert w.rested.pop() and not w.walked
    for lift in (None, 0.939):
        d.s["devices"] = {CORE_LIFT_DEVICE: lift}
        d.cut7(1.0, 620, reads, TOP_MIDDLE, NORTH)
        assert w.rested.pop() and not w.walked
    d.s["devices"] = {CORE_LIFT_DEVICE: 0.94}
    d.cut7(1.0, 640, reads, TOP_MIDDLE, NORTH)
    assert w.walked == ["a blade"], w.walked
    d.s["devices"] = {CORE_LIFT_DEVICE: 1.0}
    for n in range(8):
        d.cut7(1.0, 700 + 20 * n, reads, TOP_MIDDLE, NORTH)
    assert set(w.walked) == {"a blade"} and not w.lines_sent, (w.walked, w.lines_sent)
    d.cut7(1.0, 900, reads, d.s["blade7"], NORTH)
    assert w.presses("press x-button") == 1, w.lines_sent

    def cut(tick, at=level7_top.STANDS[378][0]):
        """Return the buttons and sticks that one sample's commands name, in their order. The unit is at the part's stand,
        or at AT."""
        w.lines_sent.clear()
        w.walked.clear()
        d.cut7(1.0, tick, reads, at, NORTH)
        return [l.split()[2] for l in w.lines_sent]
    d.s.update(blades=[0x50003], weapon=0x40002)
    assert cut(1000) == ["y-button"] and w.walked == ["part 378"]               # (another weapon is in hand)
    d.s["weapon"] = 0x50003
    assert [cut(tick) for tick in (1100, 1120, 1145)] == [["right-trigger"], [], ["b-button"]]
    blows = [line for line in w.logs if "a blow at part" in line]
    assert len(blows) == 2 and "with the trigger," in blows[0] and "with the button," in blows[1], blows
    assert w.looks[-1] == mark
    assert cut(1200, (1.1, -15.6, 93.65)) == ["left", "left"]                   # (too far off: a step nearer first)
    flags[FLOOR_SWINGING] = 1
    assert not cut(1300) and w.rested.pop()
    objects.set(1, 378, (8.0, 8.0, 95.0), 1.0, proof=True)
    flags[PARTS_VULNERABLE], flags[FLOOR_SWINGING] = 1, 0
    assert not cut(1350) and w.rested.pop()
    objects.set(1, 378, (8.0, 8.0, 95.0), 0.0)
    flags[FLOOR_SWINGING] = 1
    assert not cut(1400) and w.rested.pop() and not w.passed             # (and no other one is there)
    flags[ALL_PARTS_CUT] = 1
    assert not cut(1410) and w.passed.pop()


@check
def crew_is_awaited():
    """Before the first cut the unit can wait in the middle for an enemy within 30 units and 2 in height.
    It waits for up to 900 ticks. The timer restarts if the game goes back before the wait began
    or 3,000 ticks pass from its start."""
    w = Top("cut7", Objects())
    for tick, x, crew, stays in ((1000, 0.0, 5.0, True), (1100, 2.5, 5.0, True), (1200, 0.0, 32.0, False),
                                 (1900, 0.0, 5.0, False), (1950, 0.0, 5.0, False), (3999, 0.0, 5.0, False),
                                 (4000, 0.0, 5.0, True), (900, 0.0, 5.0, True)):
        w.walked.clear()
        w.d.s["actors"] = [Actor(7, 68, 4, (x + crew, 0.5, 92.1), 3, 1.0)]
        assert w.d.awaits_crew("the middle", TOP_MIDDLE, 1.0, tick, (x, 0.5, 92.1), NORTH) == stays == bool(w.walked)
        assert bool(w.rested) == (stays and not x), (tick, w.rested)
        w.rested.clear()


@check
def blows_at_the_crew():
    """With the blade the unit turns to the nearest enemy in reach and strikes at most once in 30 ticks,
    by the button: never by the trigger, whose blow is a leap. No blow at one farther off or on another level. A gun is
    changed for the blade first, however many rounds it has, and the blade stays in hand when nobody is near.
    For a blow the view may be up to 40 degrees off an enemy that is very near, and 14 degrees off one farther away.
    For shots the limit is 14 degrees at either distance."""
    w, at = Waits("cut7", vitality=Vitality(1, 1, 1.0, 0.5)), (0.0, 0.5, 92.1)
    w.slow_look(looks=1)
    for place in ((1.5, 0.5, 94.6), (3.0, 0.5, 92.1), (1.5, 0.5, 91.3)):
        w.d.s["actors"] = [Actor(7, 68, 4, place, 3, 1.0)]
        assert not w.d.strike(2000, at, NORTH, True) and not w.looks and w.d.s["cutting"] == 2000, place
    w.d.s["actors"] = [Actor(6, 69, 5, (0.5, 0.5, 94.0), 3, 1.0), Actor(7, 68, 4, (0.7, 0.5, 92.2), 3, 1.0),
                       Actor(8, 68, 4, (-0.9, 0.5, 92.1), 3, 1.0)]
    turned = []
    w.d.look_to = lambda place, *_: turned.append(place[:2]) or len(turned) == 1
    for tick, pulls in ((2000, 0), (2004, 1), (2008, 1), (2032, 1), (2036, 2)):
        assert w.d.strike(tick, at, NORTH, True) and w.presses("b-button") == pulls, (tick, w.lines_sent)
    assert not w.presses("trigger") and set(turned) == {(0.7, 0.5)} and w.d.s["cutting"] == 2036, turned
    assert w.d.strike(2040, at, NORTH, False) and "y-button" in w.lines_sent[-1], w.lines_sent
    aim_tolerances_degrees = []
    w.d.look_to = lambda *a: aim_tolerances_degrees.append(a[-1]) or True
    for what in ("a blow with the blade", "shots"):
        for far in (0.4, 1.9):
            w.d.pull_at(Actor(7, 68, 4, (far, 0.5, 92.1), 3, 1.0), what, 3100, at, NORTH)
    assert 35.0 < aim_tolerances_degrees[0] <= 40.0, aim_tolerances_degrees
    assert aim_tolerances_degrees[1:] == [14.0] * 3, aim_tolerances_degrees


@check
def landing_is_cleared():
    """Under the core the unit can fire from where it stands for 600 ticks at the nearest enemy that sees it
    within 4 units and 0.6 in height. No shots with a blade or an empty gun. The timer resets after 3,000 ticks."""
    at = (0.1, 12.9, 15.0)
    for y, sight, rounds, weapon, tick, shoots in ((9.9, 3, 60, 1, 2000, True), (9.9, 3, 60, 1, 2590, False),
                                                   (9.9, 3, 60, 1, 2650, False), (9.9, 3, 60, 1, 4989, False),
                                                   (9.9, 3, 60, 1, 4990, True),
                                                   (9.9, 0, 60, 1, 2000, False), (7.9, 3, 60, 1, 2000, False),
                                                   (9.9, 3, 0, 1, 2000, False), (9.9, 3, 60, 2, 2000, False)):
        w = Waits(4050, vitality=Vitality(1, 1, 1.0, 0.5), rounds=(rounds, 0), weapon=weapon, blades=[2], landing7=1990,
                  actors=[Actor(7, 89, 4, (0.1, y, 15.0), sight, 1.0)])
        w.slow_look(looks=0)
        assert w.d.clears_landing(tick, at, NORTH) == shoots == bool(w.presses("right-trigger")), (y, sight, tick)


@check
def parts_come_before_all_else():
    """Check that cutting the parts takes priority over waiting after a restore, retreating and fighting.
    The driver skips the wait after a restore on routes where it avoids combat."""
    d, calls = Waits("cut7").d, []
    for name in ("cut7", "restored", "shield", "fight"):
        setattr(d, name, lambda *_, name=name: calls.append(name) or True)
    d.s.update(passed=[("ride7", 1900)], max_tick=2040, restored={"tick": 2030, "n": 3}, vitality=Vitality(1, 1, 1.0, 0.5))
    d.play(9.0, 2044, {watches.VOLUMES: level7.VOLUMES}, None, (0.0, 0.5, 92.1), NORTH)
    assert calls == ["cut7"], calls
    for goal, stands in (("core8", False), (4053, True)):
        d = Waits(goal, restored={"tick": 3000, "n": 2}, facing=NORTH).d
        assert d.restored(9.0, 3010, ORIGIN) is stands and ("restored" in d.s) is stands, goal


@check
def down_from_the_top_floor():
    """The unit returns to the lift plate and presses the action button at its control until the lift descends.
    The floor hangs lower after the third cut, which does not count as a descent. With a blade the unit first
    strikes nearby enemies and can wait for the others at the last stand."""
    objects = Objects((93, 0x100, 0), (378, 0x101, 1), (5, 0x102, 1))
    w = Top("down7", objects, globals={ALL_PARTS_CUT: 1}, devices={CORE_LIFT_DEVICE: 1.0})
    plate = level7.CORE_LIFT[:2]
    w.d.down7(1.0, 1500, w.reads, (8.0, 6.0, 93.65), NORTH)
    assert w.walked[-1] == "the plate" and not w.lines_sent
    w.walked.clear()
    w.d.s.update(blades=[0x50003], weapon=0x50003)
    w.d.s["actors"] = [Actor(7, 70, 4, (8.6, 6.0, 93.65), 3, 1.0)]
    w.d.down7(1.0, 1540, w.reads, (8.0, 6.0, 93.65), NORTH)
    assert w.presses("press b-button") == 1 and not w.walked, (w.lines_sent, w.walked)
    w.d.s.update(actors=[Actor(7, 70, 4, (-8.0, 6.0, 93.65), 3, 1.0)], stand7=level7_top.STANDS[380][0])
    w.d.down7(1.0, 1550, w.reads, (8.0, 6.0, 93.65), NORTH)
    assert w.walked.pop() == "the last stand" and not w.walked
    w.d.s["actors"] = []
    for tick, presses in ((1600, 1), (1660, 1), (1730, 2)):
        w.d.down7(1.0, tick, w.reads, plate + (92.1,), NORTH)
        assert w.presses("press x-button") == presses, (tick, w.lines_sent)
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
    """The unit crosses the core to its north door even with enemies there. It takes the drop from the brink
    and, with skipping enabled, presses A during the scene that takes it out of the vehicle and into the hall."""
    w = Waits("core8", actors=[Actor(5, 0, 6, (3.0, 3.0, 25.0), 2, 1.0)])
    pushed = []
    w.d.push, w.d.hunt = lambda pos, fw, to, *_, **__: pushed.append(to), lambda *_: False
    assert w.stands("core8", (-4.4, 0.4, 25.0), 2000)
    assert w.passes("core8", level7.CORE_INSIDE, 2100) and w.passes("core8", (1.4, 13.4, 25.0), 2200)
    assert w.stands("fall7", (0.1, 12.0, 25.0), 5000) and not pushed
    assert w.wait("fall7", (0.1, 14.7, 25.0), 5100) and pushed.pop()[1] > 15.0 and not w.stood
    assert w.passes("fall7", (0.1, 15.5, 15.0), 5200)
    w.d.s.update(passed=[("fly7", 5300)], seat={"seat": 0})
    w.lines_sent.clear()
    assert w.wait("land7", (110.0, 0.0, 27.4), 5400) and not w.passed and w.lines_sent == ["+0 press a-button 4t"]
    hall = (114.7, -8.2, 26.5)
    assert w.wait("land7", hall, 5410) and not w.passed, "still seated in the hall"
    w.d.s["seat"] = None
    assert w.passes("land7", hall, 5420)


@check
def down_the_cores_ramp():
    """Check that the driver follows the route down the ramp and steps off its inner side without waiting.
    The simulated ramp slopes from height 30.0 to 28.65. Past its inner edge the unit drops to the lower
    floor, where the driver can wait at the door."""
    d, _, _ = driver_at_goal("core8")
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
        else:                                           # (face the route point or the door)
            i = d.s.get("known_point", 9)
            to = lead[i] if i < len(lead) else level7.CORE_INSIDE
            way = geometry.heading(here, to)
            facing = (math.cos(way), math.sin(way), 0.0)
        tick += 100
    assert d.s["goal"] > core8 and not rests and off and math.dist(off[:2], lead[1][:2]) < 0.7, (here, tick, off, rests)
    d.stand_at("core8", (0.1, 7.5, level7.CORE_INSIDE[2] - down), 1.0, 9000, (0.19, 7.46, 24.5), NORTH, 1.0, 1.5)
    assert rests, "on the door's own floor the stand is a stand"


@check
def landing_under_the_core():
    """Check that route points at least 11 above the driver's origin lie on the landing under the core.
    Allow 0.2 units either way on each horizontal axis. During a fight the driver accepts a step
    along the landing and rejects one over its inner edge."""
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
    """Check that the flight ends in the hall and two stalls less than 400 ticks apart turn it back.
    The simulation moves the vehicle toward the current waypoint and turns it toward that waypoint
    horizontally. The pitch stays at zero."""
    d, _, logs = driver_at_goal("scene7")
    sent = []
    d.send_timed = lambda lines, *_: sent.extend(l for _, l in lines)
    d.s.update(seat={"handle": 9, "seat": 0}, view=(0.0, 0.0), facing=AHEAD, globals={})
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
    """Check how along finds a point ahead of the nearest point on the current flight segment.
    These cases ask for four units. The distance carries over a bend and stops at the end of the route."""
    d, line = Waits("fly7").d, ((0.0, 0.0, 0.0), (10.0, 0.0, 0.0), (10.0, 10.0, 0.0))
    for i, at, to in ((1, (2.0, 0.0, 5.0), (6.0, 0.0, 0.0)), (1, (8.0, 0.0, 5.0), (10.0, 2.0, 0.0)),
                      (2, (10.0, 9.0, 0.0), (10.0, 10.0, 0.0))):
        assert math.dist(d.along(line, i, at, 4.0), to) < 0.01, (i, at, to)


# ---- the last room


@check
def last_room():
    """With skipping enabled, try to skip the last room's scenes after 300 ticks without an enemy within 40 units.
    The eighth level's volume count of 121 ends the seventh level and starts the eighth."""
    w = Waits("boss7", since=5900)
    w.d.hunt = lambda *_: False
    for tick, there, presses in ((6000, True, 0), (6200, False, 0), (6310, False, 1), (6400, False, 1),
                                 (6470, False, 2)):
        w.d.s["actors"] = [Actor(5, 0, 6, (130.0, 1.0, 40.0), 2, 1.0)] * there
        assert w.wait("boss7", (126.0, 0.1, 40.0), tick) and not w.passed and w.presses("a-button") == presses, tick
    d, _, logs = driver_at_goal("boss7", tick=5800)
    d.sample(9000.0, 5, level_reads((1.0, 2.0, 3.0), 121))
    assert d.goal == 5008 and "goal boss7 done" in logs[-2] and "the eighth level's play begins" in logs[-1], logs[-4:]


@check
def one_of_three_that_counts():
    """Check that the driver hunts and fights the enemy in squad 135 first in the last room.
    The room's script waits for that enemy, even when two equally strong enemies are closer.
    The driver considers the others once that enemy is gone. At other goals all three are eligible."""
    three = [Actor(1, 137, 6, (127.0, 0.1, 40.0), 3, 2.0), Actor(2, 136, 6, (128.0, 0.1, 40.0), 3, 2.0),
             Actor(3, 135, 6, (131.0, 0.1, 43.0), 3, 2.0)]
    at = (126.0, 0.1, 40.0)
    for who, them, wanted in ((3, three, three[2:]), (1, three[:2], three[:2])):
        w = Waits("boss7", actors=them)
        assert w.d.wanted(them) == wanted, who
        assert w.d.hunt(1.0, 7000, at, AHEAD, 40.0) and "to the enemy %d (squad" % who in "".join(w.logs), (who, w.logs)
        assert w.d.fight(1.0, 7000, at, AHEAD) and w.d.s["fight"]["target"] == who, (who, w.d.s["fight"])
    assert Waits(4083).d.wanted(three) == three
