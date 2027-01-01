"""port/winplay/tests/test_way_crossings.py: following a way over ledges, gaps and loose objects and around holes.

Start with level_leap for a way file's crouched `jump` onto a ledge and level_leap_run for its running
`leap` across a gap."""

from winplay import geometry
from winplay.player import common, way_walk
from winplay.tests.support import change, check, put_back
from winplay.tests.test_goals import way_text
from winplay.tests.worlds import DEFAULT_BOXES, first_walk, last_rows, stand_in_ways
from winplay.tests.level_worlds import BackWorld, WallWorld, level_world_run


class LedgeWorld(WallWorld):
    """WallWorld with a landing HIGH above the floor beyond x = EDGE.
    Only a crouched jump that starts within CLOSE of x = TAKEOFF clears the ledge. Walking back off it drops
    the player to floor level. LEAPS lists the unit's x at each jump request. LANDED is the second the player
    first came past the edge."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, edge=3.1, takeoff=2.65, close=0.2, high=1.0,
                 **world):
        self.edge, self.takeoff, self.close, self.high = edge, takeoff, close, high
        self.leaps, self.good, self.landed = [], set(), None
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, walls=(((edge, -30.0), (edge, 30.0)),), **world)
        self.base = self.eye[2]

    def play(self, now, steps):
        names = [s[2][0] for s in steps if s[1] == "press"]
        if "a-button" in names:
            self.leaps.append(round(self.unit()[0], 2))
            if "left-thumb" in names and abs(self.unit()[0] - self.takeoff) <= self.close:
                self.good.update(s[0] for s in steps)
        return WallWorld.play(self, now, steps)

    def settle(self):
        keep, up = self.walls, self.eye[2] > self.base + 0.5
        if up or self.held and self.held_line in self.good:
            self.walls = []
        WallWorld.settle(self)
        self.walls = keep
        self.eye[2] = self.base + (self.high if self.eye[0] > self.edge else 0.0)
        if self.landed is None and self.eye[0] > self.edge:
            self.landed = self.t


@check
def level_leap():
    """Checks the run-up and retries for a crouched `jump` onto a ledge. The unit takes short steps to the recorded
    takeoff point and retries missed jumps from there. If that point is too near the ledge, the unit exhausts
    its retries and abandons the way."""
    boxes = {9: ((7.0, 0.0, 1.8), 0.0, (0.8, 1.0, 1.0), common.VOLUME_NONE)}

    def ledge_run(takeoff, close):
        """Try the recorded jump with a landing that requires takeoff within CLOSE of the given x coordinate."""
        places = [[1.0, 0.0, 0.0], [2.65, 0.0, 0.0], [3.4, 0.0, 1.0], [7.0, 0.0, 1.0]]
        ways = stand_in_ways({9: places}, file="a way", jumps={9: [[3.4, 0.0, 1.0]]}, runs=[9])
        world, answer = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=LedgeWorld, ways=ways,
                                        takeoff=takeoff, close=close)
        return world, answer, first_walk(answer)

    right, _, right_walk = ledge_run(2.65, 0.2)
    assert right.passed and right.landed and right.landed < 60.0 and all(abs(x - 2.65) <= 0.2 for x in right.leaps) and \
        right_walk["jumps"] == len(right.leaps) <= 3 and right_walk["backs"] == 0, (
            right.passed, right.landed, right.leaps, right_walk)
    narrow, _, narrow_walk = ledge_run(2.65, 0.08)
    assert narrow_walk["jumps"] >= 1 and all(abs(x - 2.65) <= 0.2 for x in narrow.leaps[:way_walk.WAY_LEAPS]) and \
        (narrow.landed is not None or narrow_walk.get("leaps again", 0) >= 3), (
            narrow.passed, narrow.landed, narrow.leaps, narrow_walk)
    wrong, wrong_answer, wrong_walk = ledge_run(2.2, 0.2)
    rows = [r["what"] for r in wrong_answer.level.rows]
    assert not wrong.passed and wrong_walk.get("leaps again") == way_walk.WAY_LEAPS and wrong_walk["ended"] and \
        any("was not up" in r and "again from place 2" in r for r in rows), (wrong.leaps, wrong_walk, rows[-6:])
    return "up at %.1f s from %s; %d tries again from a run-up too near" % (
        right.landed, right.leaps, wrong_walk["leaps again"])


class GapWorld(WallWorld):
    """WallWorld with a gap between x = 3.0 and 3.9. To cross without falling, run at least 0.3 in one push
    and jump without crouching at x = 2.4 to 3.0. Otherwise the unit falls 3 units in the gap. Reaching
    x = 3.9 or beyond for the first time releases the left stick."""

    def __init__(self, *args, **world):
        WallWorld.__init__(self, *args, **world)
        self.queued_jumps = {}     # script line to (x at the start of the run-up, crouched)
        self.base, self.air, self.leaps, self.falls, self.landed = self.eye[2], False, [], 0, None

    def play(self, now, steps):
        for line, action, words, *_ in steps:
            if action == "press" and words[0] == "a-button":
                crouched = any(q[1] == "press" and q[2][0] == "left-thumb" for q in steps)
                self.queued_jumps[line] = (self.unit()[0], crouched)
        return WallWorld.play(self, now, steps)

    def settle(self):
        WallWorld.settle(self)
        x = self.eye[0]
        if self.held and self.held_line in self.queued_jumps:
            run_up_start, crouched = self.queued_jumps.pop(self.held_line)
            self.leaps.append((round(run_up_start, 2), round(x, 2)))
            self.air = not crouched and 2.4 <= x <= 3.0 and x - run_up_start >= 0.3
        if 3.0 < x < 3.9:
            if not self.air and self.eye[2] == self.base:
                self.falls += 1
            self.eye[2] = self.base if self.air else self.base - 3.0
        else:
            self.eye[2] = self.base
            if x >= 3.9 and self.landed is None:
                self.landed = self.t
                self.air, self.sticks["left"] = False, (0.0, 0.0)


class SlowGapWorld(GapWorld):
    """GapWorld in which a slow fall over the gap can look like a landing at first.
    The unit stays at landing height until the left stick returns to neutral, then drops a little on each
    read while the stick is neutral until it has fallen 3 units."""
    down = 0.0

    def settle(self):
        GapWorld.settle(self)
        if self.eye[2] < self.base or self.down:
            self.down = min(3.0, self.down + (0.2 if self.sticks["left"] == (0.0, 0.0) else 0.0))
            self.eye[0], self.eye[2] = min(max(self.eye[0], 3.4), 3.8), self.base - self.down


def check_slow_fall():
    """Check that releasing the stick starts the drop and holding it again pauses the fall."""
    world = SlowGapWorld([3.5, 0.0, 1.6], {}, ())
    for forward, drop in ((1.0, 0.0), (0.0, 0.2), (1.0, 0.2), (0.0, 0.4)):
        world.sticks["left"] = (0.0, forward)
        world.read()
        assert world.eye[2] == world.base - drop, (forward, world.eye)


@check
def level_leap_run():
    """Cross the gap with a running `leap`. A crouched `jump` without the run-up falls short.
    Check how the player recognizes a landing and how the file supplies or defaults the run-up distance."""
    check_slow_fall()
    boxes = {9: ((5.5, 0.0, 0.8), 0.0, (0.8, 1.0, 2.0), common.VOLUME_NONE)}
    places = [[1.0, 0.0, 0.0], [2.1, 0.0, 0.0], [4.3, 0.0, 0.0], [5.5, 0.0, 0.0]]
    base = stand_in_ways({9: places}, file="a way", runs=[9])
    run_world, run_answer = level_world_run(
        limit=120.0, boxes=boxes, waits=(9,), kind=GapWorld, ways=dict(base, leaps={9: [([4.3, 0.0, 0.0], 0.6)]}))
    rows = [r["what"] for r in run_answer.level.rows]
    assert run_world.passed and not run_world.falls and len(run_world.leaps) == 1 and \
        any("a run of " in r and "and a jump" in r for r in rows), (
            run_world.passed, run_world.falls, run_world.leaps, [r for r in rows if "way" in r][-12:])
    # a landing short of its place: the rest is walked, not leapt, and nothing leads back over the gap
    far = {9: [[1.0, 0.0, 0.0], [2.1, 0.0, 0.0], [4.9, 0.0, 0.0], [5.5, 0.0, 0.0]]}
    short_world, short_answer = level_world_run(
        limit=120.0, boxes=boxes, waits=(9,), kind=GapWorld,
        ways=dict(base, ways=far, leaps={9: [([4.9, 0.0, 0.0], 0.6)]}))
    short_walk = first_walk(short_answer)
    assert short_world.passed and not short_world.falls and len(short_world.leaps) == 1 and \
        short_walk["leaps landed"] == 1, (short_world.passed, short_world.falls, short_world.leaps, short_walk)

    # Without the settling interval, a falling unit still at landing height counts as having landed.
    keep, landed = way_walk.WAY_LEAP_WAIT, []
    with put_back():
        for wait in (keep, 0.0):
            change(WAY_LEAP_WAIT=wait)
            _, slow_answer = level_world_run(
                limit=60.0, boxes=boxes, waits=(9,), kind=SlowGapWorld,
                ways=dict(base, ways=far, leaps={9: [([4.9, 0.0, 0.0], 0.0)]}))
            walks = slow_answer.level.summary()["way file"]["walked"]
            landed.append(sum(walk.get("leaps landed", 0) for walk in walks))
    assert landed[0] == 0 and landed[1] >= 1, landed
    crouch_world, crouch_answer = level_world_run(
        limit=60.0, boxes=boxes, waits=(9,), kind=GapWorld, ways=dict(base, jumps={9: [[4.3, 0.0, 0.0]]}))
    assert not crouch_world.passed and crouch_world.falls >= 1 and \
        any("was not up" in r["what"] for r in crouch_answer.level.rows), (crouch_world.passed, crouch_world.falls)
    lines = "level 30\nway 9  1 0 0  2.1 0 0  4.3 0 0  5.5 0 0\nleap 9  4.3 0 0  0.6\nleap 9: 5.5 0 0\n"
    got = way_text(lines, "way.txt")["leaps"]
    assert got == {9: [([4.3, 0.0, 0.0], 0.6), ([5.5, 0.0, 0.0], common.WAY_LEAP_RUN)]}, got
    return "over at %.1f s, jumped at %.2f after a run from %.2f; %d falls with a crouched jump from standing" % (
        run_world.landed, run_world.leaps[0][1], run_world.leaps[0][0], crouch_world.falls)


class ThingWorld(WallWorld):
    """WallWorld with a loose thing 0.88 high on the floor over x 3.0 to 4.0: the player's unit steps up onto it and down
    again."""
    high = 0.88
    ground = None

    def settle(self):
        if self.ground is None:
            self.ground = self.eye[2]
        WallWorld.settle(self)
        self.eye[2] = self.ground + (self.high if 3.0 <= self.eye[0] <= 4.0 else 0.0)


@check
def level_thing():
    """Standing on a loose object 0.88 above the recorded place counts as reaching it.
    Reducing the upward tolerance to 0.6 causes failed pushes or steps back."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), common.VOLUME_NONE)}
    places = [[1.0, 0.0, 0.0], [2.4, 0.0, 0.0], [3.5, 0.0, 0.0], [4.8, 0.0, 0.0], [7.0, 0.0, 0.0]]

    def walk_over():
        """Walk the same way with the current upward tolerance and return the world and first walk."""
        ways = stand_in_ways({9: places}, file="a way")
        world, answer = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=ThingWorld, ways=ways)
        return world, first_walk(answer)

    world, walk = walk_over()
    with put_back():
        change(WAY_OVER=common.WAY_HIGH)
        _, reduced_walk = walk_over()
    assert world.passed and walk["failed"] == 0 and walk["backs"] == 0, (world.passed, walk)
    assert reduced_walk["failed"] >= 3 or reduced_walk["backs"] > 0, reduced_walk
    return "over the thing and on, volume 9 at %.0f s with no failed push; with 0.6 up %d failed, %d steps back" % (
        world.passed[0][1], reduced_walk["failed"], reduced_walk["backs"])


@check
def level_holes():
    """A `hole` line diverts the walk around a hole on the current floor. Compare the same walk with
    no hole and with a hole on another floor. Inside the rim, turn an inward push sideways and leave an
    outward push alone. Also check blind_jump(), which is about `edges` lines: beside an edge a stalled push is
    retried with a jump only if its target is high enough above the unit."""
    class HoleWorld(BackWorld):
        """Notes how near the unit came to the hole's middle."""
        nearest = 99.0

        def read(self):
            BackWorld.read(self)
            self.nearest = min(self.nearest, geometry.flat(self.unit(), (0.5, 3.0)))
    # The box past this hole is aligned with the axes, unlike the usual volume 12.
    boxes = {9: DEFAULT_BOXES[9], 12: ((-2.0, 4.0, 0.8), 0.0, (1.2, 0.8, 2.0), common.VOLUME_NONE)}
    got = {}
    for name, holes in (("line", [(0.5, 3.0, 0.0, 0.8)]), ("none", []), ("other floor", [(0.5, 3.0, 5.0, 0.8)])):
        places = [[2.5, 2.5, 0.0], [-1.5, 3.5, 0.0], [-2.0, 4.0, 0.0]]
        ways = stand_in_ways({12: places}, start=(0.0, 0.0, 1.0, 0.0), holes=holes)
        world, answer = level_world_run(limit=300.0, boxes=boxes, kind=HoleWorld, cell=0.0, ways=ways)
        assert world.passed_waits() == [9, 12], (name, world.passed, last_rows(answer.level, 8))
        got[name] = (world.nearest, answer.level.holes_passed, world.passed[-1][1])
    assert got["line"][0] >= 0.7 and got["line"][1] >= 1 and all(got[k][0] < 0.4 and not got[k][1] for k in (
        "none", "other floor")), got
    lv = answer.level
    lv.ways["holes"] = [(0.5, 3.0, 0.0, 0.8)]
    here = {"unit center": [0.0, 3.0, 1.0], "direction": [1.0, 0.0, 0.0]}      # (0.5 from the middle, facing it)
    steps, note = lv.past_holes(here, [("stick", ["left", "0.00", "1.00"]), ("stick", ["left", "0", "0"], "+4r")], "a push", 4)
    assert abs(float(steps[0][1][1])) > 0.99 and abs(float(steps[0][1][2])) < 0.01 and "turned 90 degrees" in note and \
        len(steps) == 2, (steps, note)
    away = [("stick", ["left", "0.00", "-1.00"]), ("stick", ["left", "0", "0"], "+4r")]
    assert lv.past_holes(here, away, "a push", 4) == (away, "a push")

    # Near an edge, retry a stalled push with a jump only if the target is more than BLIND_JUMP_UP higher.
    level_ways = lv.ways
    lv.passed.append((0, 12))
    for edges, up, want in (((), 0.0, True), ((12,), 0.0, False), ((12,), 0.1, False), ((12,), 0.5, True), ((9,), 0.0, True)):
        lv.ways, lv.target, lv.current_way = dict(level_ways, edges=set(edges)), None, None
        assert lv.blind_jump([0.0, 3.0, 1.0], [1.0, 3.0, 1.0 + up]) is want, (edges, up)
    lv.ways = level_ways
    parsed = way_text("level 30\nstart 0 0 1.6 0\nhole 1 2 3 0.5\nhole 4 5 6 1\n", "way.txt")
    assert parsed["holes"] == [(1.0, 2.0, 3.0, 0.5), (4.0, 5.0, 6.0, 1.0)]
    return "past the hole's middle at %.2f with the line, at %.2f without; %d pushes turned; volume 12 at %.0f and %.0f s" % (
        got["line"][0], got["none"][0], got["line"][1], got["line"][2], got["none"][2])
