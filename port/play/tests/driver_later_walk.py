"""Check how the driver follows planned routes in the later levels.

Start with later_level_walked for a complete simulated level. OneWay tests individual moves,
including turns, blocked paths and rides up columns. AtWait and Gap test jumps and falls.
"""
import math

from driver import look, watches
from driver.enemies import Actor
from driver.planned_walk import Nearest, WayPlace
from tests.common import AHEAD, ORIGIN, a_driver, box_reads, check, facing, load_drive, walk_of
from tests.worlds import MADE_UP, NoPlanner, ToyAim, made_up_level, one_wait

STILL = (0.0, 0.0)          # the stick let go
RUN, EVERY = 0.066, 4       # a unit's way in a tick, and the ticks between two looks


class Due:
    """The lines the driver sends, each at its tick. A `drop` forgets all lines still waiting as soon as it is sent."""

    def __init__(self):
        self.tick, self.due = 0, []

    def send(self, lines):
        at = self.tick
        for wait, *words in (l.split() for l in lines):
            at += int(wait.strip("+t"))
            self.due = [] if words == ["drop"] else self.due + [(at, words)]
        return 1

    def now(self):
        """Take the lines that are due off the list and return their words."""
        made = [words for at, words in self.due if at <= self.tick]
        self.due = [x for x in self.due if x[0] > self.tick]
        return made


# ---- a whole made-up level

BOXES = {0: ((5.0, 0.0, -0.5), (2.0, 2.0, 3.0)), 1: ((20.0, 0.0, -0.5), (2.0, 2.0, 3.0))}
FLOORS = {"name": "made up", "thousand": 90000, "friends": (), "switches": ((0, 0, 1),),
          "goals": (90000, "control", "gap", "wait", "over"),
          "waits": {"control": (("use", (10.0, 1.0, 0.6), (0.0, -0.8), ("global", 7)),),
                    "gap": (("fall", (21.0, 1.0, 0.0, 30.0), ("inside", 1)),),
                    "wait": (("wait", ("global", 8)),)}}


class StraightLines(NoPlanner):
    """A planner that knows straight lines only, and says which structures it is told to lay out ahead."""

    def __init__(self):
        NoPlanner.__init__(self)
        self.early = []

    def ahead(self, structures):
        self.early.append(structures)

    def got(self, number):
        q = self.asked[number - 1]
        if "machines" in q:
            return {"machines": []}
        to = q.get("point") or [c + 1.0 for c in BOXES[q["volume"]][0][:2]]
        return {"way": [[*q["at"], "walk"], [to[0], to[1], 0.0, "walk"]], "end": "there", "to": q.get("volume")}


class Walk:
    """That level played: a unit that looks along x, and a corner between x 15 and 15.5 that it slides along."""

    def __init__(self):
        self.script, self.logs, self.pos, self.stick = Due(), [], [0.0, 1.0, 0.0], STILL
        # the globals that are on, where the button was held, what was looked at, and the goals gone after
        self.on, self.pressed, self.looked, self.seen = set(), set(), [], set()
        self.d = d = load_drive().Driver(self.script.send, lambda: "", self.logs.append)
        d.later_begin(1.0, 1000, MADE_UP, tuple(self.pos))
        d.s["planner"] = StraightLines()
        d.look_to = lambda place, *_, **k: self.looked.append(place) or False
        self.goal = d.goals[0]

    def look(self, tick):
        """A look of the driver; global 8 comes on once the wait for it has lasted more than 200 ticks."""
        d = self.d
        self.goal = d.goal
        self.seen.add(self.goal)
        reads = dict(box_reads(BOXES), **{watches.global_spec(n): int(n in self.on) for n in (7, 8)})
        d.later_walk(tick / 30.0, tick, reads, tuple(self.pos), AHEAD, self.goal)
        if self.goal == "wait" and tick - d.s["passed"][-1][1] > 200:
            self.on.add(8)

    def move(self):
        for words in self.script.now():
            if words[:2] == ["stick", "left"]:
                self.stick = walk_of(*words[2:])
            elif words[:2] == ["press", "x-button"]:
                self.pressed.add((tuple(self.pos), self.goal))
                self.on.add(7)
        x, y = self.pos[0] + RUN * self.stick[1], self.pos[1] - RUN * self.stick[0]
        if not (15.0 < x < 15.5 and self.pos[1] < 1.6):
            self.pos[0] = x
        if not (15.0 < self.pos[0] < 15.5 and y < 1.6):
            self.pos[1] = y

    def play(self):
        for tick in range(1000, 9000):
            self.script.tick = tick
            if tick % EVERY == 0:
                self.look(tick)
            self.move()
            if self.goal == "over":
                return self
        raise AssertionError((self.pos, self.goal, self.logs[-6:]))


@check
def later_level_walked():
    """Into a volume; before a control on the side its step names, with the button held there; straight over a gap that
    the floors do not have, past a corner that holds the unit; a wait that ends by a global; and the last goal, where
    nothing is pressed."""
    with made_up_level(FLOORS):
        w = Walk().play()
    assert not w.script.due and w.stick == STILL, (w.script.due, w.stick)
    passed = w.d.s["passed"]
    assert [g for g, _ in passed] == [90000, "control", "gap", "wait"] and w.seen == set(FLOORS["goals"]), w.logs[-6:]
    assert passed[3][1] - passed[2][1] >= 200, passed
    (where, goal), = w.pressed
    assert goal == "control" and math.dist(where[:2], (10.0, 0.2)) <= 0.36 and w.looked[-1] == (10.0, 1.0, 0.6), where
    early = w.d.s["planner"].early
    assert early and all(e == [1] for e in early), "the one structure that a switch leads to from here"


# ---- one way

WAY = [WayPlace(0.0, 0.0, 0.0, "walk"), WayPlace(8.0, 0.0, 0.0, "walk")]


def on_a_way(places=WAY, i=1, end="there", aim=None):
    """Build a route in the driver's format. Index i identifies the next point to reach."""
    return {"way": [WayPlace(*place) for place in places], "i": i, "best": None, "tried": 0, "end": end, "t": 100, "key": 1,
            "st": 0, "aim": aim}


class OneWay:
    """A driver on a route through a made-up level. sent has the walks it pushes for. With pushes_only, pushes keeps
    the driver's jump argument, or None when omitted."""

    def __init__(self, pushes_only=False):
        self.sent, self.pushes = [], []
        self.d = d = load_drive().Driver(self.take, lambda: "", lambda text: None)
        d.look_to = lambda *a, **k: False
        d.s.update(later=MADE_UP, goal=0, view=(0.0, 0.0), planner=NoPlanner())
        d.look = look.Look(ToyAim.CURVE, ToyAim.THRESHOLD, ToyAim.RAMPS, ToyAim.SPEED)
        if pushes_only:
            d.push = lambda *a, **k: self.pushes.append(k.get("jump")) or True

    def take(self, lines):
        self.sent += [walk_of(*w[3:]) for w in (l.split() for l in lines) if w[1:3] == ["stick", "left"]]

    def follow(self, tick, w, pos=(2.0, 0.0, 0.0), view=0.0):
        """Run one sample on the route and return the first nonzero movement, or STILL if there is none.
        The view starts at the given angle in degrees to the left."""
        del self.sent[:]
        self.d.s["view"] = view, 0.0
        ahead = facing(view)
        self.d.later_follow(tick / 30.0, tick, pos, ahead, 1, w)
        return next((walk for walk in self.sent if walk != STILL), STILL)


UP = one_wait(up=())


def ground(row):
    """The floor round (2, 0) as the planner tells it, each row the same: # a wall, o a fall."""
    return {"at": (2.0, 0.0, 0.0), "corner": [-1.0, -3.0], "size": 0.2, "rows": [row] * 30}


@check
def later_rim_is_no_wall():
    """No step is made toward a floor's rim, which the floor's map draws like a wall with the fall right behind it.
    One toward a thick wall, or over a curb with floor behind it, may be tried."""
    drive = load_drive()
    for behind, safe in (("##" + "ooooo", False), ("#" * 10 + "oo", False), ("#" * 11 + "oo", True), ("##" + ".....", True)):
        d = drive.Driver(lambda *a: None, lambda: "", lambda *a: None)
        d.s.update(later=MADE_UP, ground=ground("......." + behind))
        d.middle_line = lambda: None
        assert d.footing((0.0, 0.0, 0.0), 0.0, 1.15) == safe, behind


@check
def later_column():
    """The unit stays at the foot of the rising column until within 0.4 of the top, then walks out."""
    w = on_a_way([(0.0, 0.0, 0.0, "walk"), (4.0, 0.0, 0.0, "walk"), (5.0, 0.0, 3.0, "carried"),
                  (9.0, 0.0, 3.0, "walk")], i=2)
    with made_up_level(UP):
        one = OneWay()
        for tick, z in ((100, 0.0), (104, 1.8)):
            assert one.follow(tick, w, (4.05, 0.0, z)) == STILL and w["i"] == 2, one.sent
        x, y = one.follow(108, w, (4.05, 0.0, 2.9))
    assert y > 0.6 and abs(x) < 0.05, (x, y)


@check
def later_wide_turn():
    """Check that the driver starts walking after 12 samples of a wide turn.
    If the view swings back and forth without progress, the driver eventually reports a blocked route."""
    with made_up_level(UP):
        one = OneWay()
        first_moving_sample = next(k for k in range(20)
                                   if one.follow(200 + 4 * k, on_a_way(), view=120.0) != STILL)
        assert first_moving_sample == 12, first_moving_sample
        one, blocked, w = OneWay(pushes_only=True), [], on_a_way()
        one.d.view_turning = lambda *a: False
        one.d.later_blocked = lambda seconds, tick, *more: blocked.append(tick)
        start, turn_allowance = 4000, 400
        for tick in range(start, start + 2000, 8):
            one.follow(tick, w, view=120.0 if tick // 8 % 6 < 4 else 20.0)
    assert blocked and turn_allowance < blocked[0] - start < 2 * turn_allowance, blocked[:1]


@check
def later_pushes_end():
    """Check that new commands cancel stick releases scheduled by the previous sample.
    The view stops turning when it faces the route. The jump keeps the movement stick down for its
    full duration even if the previous walk ends sooner."""
    with made_up_level(UP):
        script, one = Due(), OneWay()
        one.d.send, sticks = script.send, {"left": STILL, "right": STILL}

        def at(tick, does=lambda: None):
            script.tick = tick
            does()
            sticks.update((w[1], tuple(map(float, w[2:]))) for w in script.now() if w[0] == "stick")
            return sticks
        w = on_a_way()
        one.d.s["later_turned"] = 13        # (its wait for a turn of the view is over)
        assert at(200, lambda: one.follow(200, w, view=40.0))["right"] != STILL
        assert at(204, lambda: one.follow(204, w, view=5.0))["right"] == STILL
        at(208, lambda: one.follow(208, w, pos=(5.6, 0.0, 0.0)))
        at(210, lambda: one.d.step_to((5.6, 0.0, 0.0), AHEAD, (8.0, 0.0, 0.0), 40, 210, jump="crouched"))
        assert all(at(tick)["left"][1] > 0.9 for tick in range(211, 250)) and at(260)["left"] == STILL


@check
def later_look_ends_the_walk():
    """The view is turned to an enemy or a control only once the walk's last push is let go: it would bend with the
    view, off a ledge say. The second look leaves the turn alone."""
    with made_up_level(UP):
        for look_there in ("look_at", "look_to"):
            one, lines = OneWay(), []
            one.d.look_to = type(one.d).look_to.__get__(one.d)
            one.follow(200, on_a_way())
            one.d.send = lines.extend
            for tick in (204, 208):
                assert getattr(one.d, look_there)((2.0, 4.0, 0.62), (2.0, 0.0, 0.0), AHEAD, tick)
            assert lines[:3] == ["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"], (look_there, lines)
            assert len(lines) == 5 and lines[3].startswith("+0 stick right -"), (look_there, lines)


@check
def later_back_onto_the_line():
    """From beside the way back onto it, in a slant."""
    with made_up_level(UP):
        one = OneWay()
        one.d.s["later_turned"] = 13        # (its wait for a turn of the view is over)
        x, y = one.follow(600, on_a_way(), (2.0, 0.6, 0.0))
    assert abs(math.degrees(math.atan2(x, y)) - math.degrees(math.atan2(0.6, 1.2))) < 2.0, (x, y)


@check
def later_held():
    """Check how the driver gets past an obstacle. On open ground it tries two jumps and a step to each side.
    Without a floor map it tries only moves over known ground. A straight trail allows the jumps but no
    sidesteps. Without a trail it tries neither."""
    walked = [(2.0 + 0.3 * k, 0.0, 0.0) for k in range(-9, 9)]
    for floor, trail, wanted in ((ground("." * 30), (), ["crouched"] * 2 + [None] * 2), (None, (), []),
                                 (None, walked, ["crouched"] * 2)):
        with made_up_level(UP):
            one, w = OneWay(pushes_only=True), on_a_way()
            one.d.s.update(trail=trail, ground=floor)
            for tick in range(2000, 2190, 4):
                one.follow(tick, w)
        assert [j or None for j in one.pushes] == wanted, (trail, one.pushes)


@check
def later_held_while_the_view_turns():
    """Put off a jump if the view is due to finish turning in less than 60 ticks."""
    with made_up_level(UP):
        one, w = OneWay(pushes_only=True), on_a_way()
        w["best"], one.d.s["later_turn_ends"], one.d.s["ground"] = Nearest(1, 6.0, 2150), 2210, ground("." * 30)
        for tick in range(2200, 2220, 4):
            one.follow(tick, w)
            assert len(one.pushes) == (tick >= 2210), (tick, one.pushes)


@check
def later_step_away_from_an_edge():
    """A step back from an enemy leaves floor behind the unit, for a blow throws it farther than the step: straight back on
    open floor and before a wall, and round the enemy where the floor ends soon behind it."""
    for floor, back in ((ground("." * 30), True), (ground("." * 13 + "#" * 17), True), (ground("." * 14 + "o" * 16), False)):
        with made_up_level(UP):
            one, f = OneWay(), {"steps": 0}
            one.d.s["ground"] = floor
            one.d.step_back(f, (-0.6, 0.0, 0.0), ORIGIN, 100)
        way = math.degrees(f["step"]["way"])
        assert (abs(way) < 1.0) == back and (back or abs(way) > 89.0), (floor["rows"][0], way)


@check
def later_step_in_from_an_edge():
    """A unit with a fall close by steps in from it, also from the very rim. It avoids dodging to a place at an edge
    unless already that close to one. In the open it dodges as ever. It steps in only on or beside known floor."""
    # The floor ends 3.0 and 0.4 units ahead of the unit, then 0.2 and 0.6 units behind it.
    for column, steps_in in ((30, False), (17, True), (14, True), (12, False)):
        with made_up_level(UP):
            one, f = OneWay(), {"steps": 0}
            one.d.s["ground"] = dict(ground("." * column + "o" * (30 - column)), corner=[-3.0, -3.0])
            assert one.d.step_in(f, ORIGIN, 100) == steps_in == ("step" in f), (column, f)
        assert not steps_in or abs(math.degrees(f["step"]["way"]) - 180.0) < 1.0, f
    foe, narrow = Actor(3, 40, 3, (-6.0, 0.0, 0.0), 3, 1.0), ["o" * 30] * 9 + ["." * 30] * 12 + ["o" * 30] * 9    # (y -1.2 to 1.2)
    for rows, dodges in ((["." * 30] * 30, 1), (narrow, 0)):
        with made_up_level(UP):
            one, f = OneWay(), {"steps": 0, "dodges": 0}
            one.d.s.update(ground=dict(ground(""), rows=rows), hit_at=95)
            one.d.dodge(f, 100, ORIGIN, 6.0, foe)
        assert f["dodges"] == dodges, f


@check
def later_low_rim():
    """Check when the driver jumps over a low rim that blocks the unit.
    It jumps if the planned route drops beyond the rim. It keeps trying to walk but skips the jump if the route
    continues at the same height but the floor ends."""
    for how, z, hops in (("drop", -3.4, 2), ("walk", 0.2, 0)):
        with made_up_level(UP):
            one = OneWay(pushes_only=True)
            one.d.s["ground"] = ground("." * 18 + "o" * 12)
            w = on_a_way([(0.0, 0.0, 0.0, "walk"), (2.5, 0.0, 0.2, "walk"), (3.2, 0.0, z, how)])
            for tick in range(2400, 2500, 4):
                one.follow(tick, w)
        assert one.pushes == ["crouched"] * hops, (how, one.pushes)


@check
def later_fallen_off_the_way():
    """The next plan favors a route around the place where the unit falls off its way. Without that the planner can
    give the same way after each fall, as over the corner of a gap in the tenth level's car. A unit 1.0 under its way
    has not fallen, and keeps it."""
    for z, held in ((-1.8, [[3.0, 0.0, 0.0]]), (-1.0, None)):
        with made_up_level(UP):
            one, w = OneWay(), on_a_way([(0.0, 0.0, 0.0, "walk"), (6.0, 0.0, 0.0, "walk")])
            one.d.s["later_way"] = w
            one.follow(300, w, (3.0, 0.4, z))
            assert (one.d.s["later_way"] is None) == bool(held), z
            one.d.ask_way(10.0, 304, {}, (3.0, 0.4, z), 1, {"point": (6.0, 0.0, 0.0)}, 0)
        assert [list(p) for p in one.d.s["planner"].asked[-1]["held"]] == (held or []), (z, one.d.s["planner"].asked)


@check
def later_no_return_over_a_pit():
    """Check that the driver abandons the return route after a retreat if a pit blocks the next step.
    A fight can push the unit off the route, as at the start of level 14. The driver keeps walking
    on open ground and when the map shows no floor under the unit, as on a lift or a car."""
    for floor, goes in ((ground("." * 30), True), (ground("." * 12 + "o" * 6 + "." * 12), False), (ground("o" * 30), True)):
        with made_up_level(UP):
            one = OneWay(pushes_only=True)
            one.d.s.update(ground=floor, **{"return": [(3.0, 0.0, 0.0)], "return_from": 2000})
            assert one.d.returning(2004, ORIGIN, AHEAD) == goes == bool(one.pushes) == ("return" in one.d.s), one.pushes


@check
def later_deep_drop():
    """At half the pace over the rim of a deep drop, and in the air over its foot; at a run before that, and over a low
    step."""
    for x, deep, pace in ((1.0, 2.9, 1.0), (3.2, 2.9, 0.5), (4.2, 2.9, 0.5), (3.2, 1.0, 1.0)):
        way = [(0.0, 0.0, 0.0, "walk"), (4.0, 0.0, 0.0, "walk"), (4.6, 0.0, -deep, "drop"), (9.0, 0.0, -deep, "walk")]
        with made_up_level(UP):
            _, ahead = OneWay().follow(300, on_a_way(way, i=2 if x > 4.0 else 1), (x, 0.0, 0.0))
        assert abs(ahead - pace) < 0.02, (x, deep, ahead)


@check
def stranded_unit_goes_back():
    """More than 900 ticks at a place where the planner finds no floor: back to the checkpoint. Not where the way is
    for an enemy: a unit that waits on a car looks for one too."""
    for key, back in ((1, True), (("foe", 7), False)):
        with made_up_level(UP):
            one, went = OneWay(), []
            one.d.s["planner"] = planner = NoPlanner()
            planner.got = lambda number: {"way": [], "end": "no floor"}
            one.d.scene_plays, one.d.back_to_checkpoint = lambda reads: False, went.append
            for tick in range(1000, 2200, 10):
                one.d.later_go(tick / 30.0, tick, {watches.STRUCTURE: 0}, ORIGIN, AHEAD, key,
                               {"point": (9.0, 0.0, 0.0)})
        assert bool(went) == back, (key, went)


@check
def answer_for_a_place_left_behind():
    """Discard a route and ask again if the car has moved the unit more than 1.0 horizontally since the request."""
    for carried, asks in ((0.5, 1), (2.0, 2)):
        with made_up_level(UP):
            one, planner = OneWay(), StraightLines()
            one.d.s.update(planner=planner, structures=2)
            for tick, x in ((100, 0.0), (104, carried), (108, carried)):
                one.d.later_go(tick / 30.0, tick, {watches.STRUCTURE: 0}, (x, 0.0, 0.0), AHEAD, 1,
                               {"point": (9.0, 0.0, 0.0)})
        assert [q["at"][0] for q in planner.asked] == [0.0, carried][:asks], planner.asked


@check
def later_floors_end():
    """Where the floors go no nearer: the second time one hop toward the goal, but into no fall."""
    for blocks, letter, hops in ((0, ".", 0), (1, ".", 1), (1, "o", 0)):
        with made_up_level(UP):
            one, w = OneWay(pushes_only=True), on_a_way((), end="near", aim=(9.0, 0.0, 0.0))
            one.d.s.update(later_blocks={1: blocks}, ground=ground(letter * 30))
            for tick in range(2300, 2352, 4):
                one.d.later_blocked(tick / 30.0, tick, (2.0, 0.0, 0.0), AHEAD, 1, w, "the floors go no nearer")
        assert one.pushes == ["crouched"] * hops, (blocks, letter, one.pushes)


# ---- jumps


class AtWait:
    """Run the driver at a made-up level's only wait and record each push as (tick, target, jump).
    The constructor's step argument gives the initial step index and the tick when that step begins.
    The step method returns the index after one sample, or None when the wait ends."""

    def __init__(self, name, step=(0, 1000)):
        self.name, self.pushes, self.logs = name, [], []
        self.d = d = load_drive().Driver(lambda lines: 1, lambda: "", self.logs.append)
        d.later_begin(1.0, 1000, MADE_UP, ORIGIN)
        d.push = self.push
        d.s["later_step"] = {name: step}

    def push(self, pos, fw, target, ticks, tick, why, jump=False, pace=1.0):
        self.pushes.append((tick, target, jump))
        return True

    def step(self, tick, *pos):
        """One look from a place: the number of the wait's step after it, None once it is passed."""
        self.d.later_walk(tick / 30.0, tick, {}, pos, AHEAD, self.name)
        return self.d.s["later_step"].get(self.name, (None,))[0]


FROM, TO = (0.0, 0.0, 0.0), (2.0, 0.0, 1.6)
LEAP = one_wait(up=(("fall", FROM + (9.0,), ("near", FROM, 0.4)), ("leap", TO, FROM, ("above", 1.4), ("lost", -1.0))))
RIM = one_wait(rim=(("fall", (1.0, 0.0, 0.0, 14.0), ("ticks", 9000)),))
OVER, BACK = (TO, "crouched"), (FROM, False)            # a jump over, and a walk back to where it begins


@check
def later_leap():
    """Check that the unit reaches the takeoff point and makes a crouching jump.
    It waits more than 70 ticks before trying again. If it falls short, it returns to within 0.45 of the takeoff
    point horizontally unless it stands more than 0.8 above that point and closer to the destination horizontally.
    In that case it jumps from there."""
    with made_up_level(LEAP):
        w = AtWait("up")
        for tick in range(1000, 1160, 4):
            step = w.step(tick, 0.1, 0.0, 0.0)
        jumps = [tick for tick, *how in w.pushes]
        assert step == 1 and len(jumps) == 3 and all(p[1:] == OVER for p in w.pushes), w.pushes
        assert all(70 < b - a <= 76 for a, b in zip(jumps, jumps[1:])), jumps
        w.step(1240, 1.0, 0.0, 0.0)
        assert w.pushes[-1][1:] == BACK, w.pushes[-1]
        w = AtWait("up", (1, 1000))
        w.step(1400, 1.2, 0.0, 1.0)
        assert w.pushes == [(1400, *OVER)], w.pushes


@check
def later_leap_ends():
    """Check how the driver decides whether a jump succeeds or needs another attempt.
    It takes 10 ticks of steady height for a landing. Landing too low restarts the wait.
    Two samples four ticks apart at the same height near the top of a jump do not establish a landing."""
    with made_up_level(LEAP):
        w = AtWait("up", (1, 1200))
        assert w.step(1244, 1.5, 0.0, 1.7) == 1 and not w.d.s["passed"], w.d.s["passed"]
        assert [w.step(tick, 1.5, 0.0, -1.4) for tick in (1248, 1252, 1256, 1260)][-1] == 0, w.logs
        assert "again" in "".join(w.logs[-2:]), w.logs[-3:]
        for tick, x, z in ((1264, 0.0, 0.0), (1268, 2.0, 1.6), (1272, 2.0, 1.6), (1276, 2.0, 1.3), (1280, 2.0, 1.6),
                           (1284, 2.0, 1.6)):
            w.step(tick, x, 0.0, z)
        assert w.d.s["goal"] == 0, "two looks alike at a jump's top are no stand"
        w.step(1288, 2.0, 0.0, 1.6)
        w.step(1292, 2.0, 0.0, 1.6)
        assert [g for g, _ in w.d.s["passed"]] == ["up"], w.logs[-4:]


@check
def later_rim_before_a_fall():
    """A low rim 1.0 before the place, which a step aside does not lead round, holds the unit whatever is pushed: a jump
    over it, and again. No new push for 30 ticks after a jump. From 5 off it tries a jump only after 300 ticks."""
    with made_up_level(RIM):
        for x, first, last in ((0.0, 220, 300), (-4.0, 400, 500)):
            w = AtWait("rim", (0, 100))
            for tick in range(100, 700, 4):
                w.step(tick, x, 0.0, 0.0)
            hops = [tick for tick, _, jump in w.pushes if jump]
            assert first < hops[0] < last and len(hops) >= 2, (x, hops)
            assert all(b - a >= 30 for a, b in zip(hops, hops[1:])), hops
            assert not [t for t, *_ in w.pushes for h in hops if h < t < h + 30], w.pushes


@check
def later_fall_begun_again():
    """Check that a new attempt starts with a straight walk toward the edge.
    For the first 60 ticks the unit walks straight ahead even if it tries sidesteps and jumps at the same
    distance on the previous attempt."""
    with made_up_level(RIM):
        w = AtWait("rim", (0, 100))
        for tick in (*range(100, 700, 4), *range(900, 960, 4)):
            w.step(tick, 0.0, 0.0, 0.0)
        again = [how for tick, *how in w.pushes if tick >= 900]
        assert len(again) == 15 and all(how == [(1.0, 0.0, 0.0, 14.0), False] for how in again), again


class Gap:
    """A gap of 3.8 after x 10, onto a floor 1.7 lower. The unit runs 0.07 a tick, rises 1.05 and is in the air for some
    70 ticks. Until the tick blocked somebody stands in the way."""

    WAIT = one_wait(gap=(("spring", (16.0, 0.0, -1.7), (7.0, 0.0, 0.0), (10.0, 0.0, 0.0), ("at", -1.7)),))

    def __init__(self, blocked):
        self.script, self.logs, self.blocked = Due(), [], blocked
        self.pos, self.stick, self.up, self.jumps = [5.0, 1.0, 0.0], STILL, None, []
        self.d = d = load_drive().Driver(self.script.send, lambda: "", self.logs.append)
        d.later_begin(1.0, 100, MADE_UP, tuple(self.pos))
        d.later_go = lambda seconds, tick, reads, pos, fw, goal, to: d.push(pos, fw, to["point"], 8, tick, "later")
        d.look_at = lambda *a: False

    def move(self, tick):
        for words in self.script.now():
            if words[:2] == ["stick", "left"]:
                self.stick = walk_of(*words[2:])
            elif words[:2] == ["press", "a-button"] and self.up is None:
                self.up = tick
                self.jumps.append(self.pos[0])
        if not (tick < self.blocked and self.pos[0] >= 8.5 and self.stick[1] > 0.0):
            self.pos[0] += 0.07 * self.stick[1]
        self.pos[1] -= 0.07 * self.stick[0]
        floor = 0.0 if self.pos[0] < 10.0 else -1.7 if self.pos[0] > 13.8 else None
        if self.up is None:
            assert floor is not None, ("walked off", self.pos, self.jumps, self.logs)
            return
        t = tick - self.up
        self.pos[2] = 1.05 - 1.05 * ((t - 27) / 27.0) ** 2
        if t > 5 and floor is not None and self.pos[2] <= floor:
            self.pos[2], self.up = floor, None
        assert self.pos[2] > -2.5, ("fell", self.pos, self.jumps, self.logs)

    def cross(self):
        for tick in range(101, 3000):
            self.script.tick = tick
            if tick % 5 == 0:
                self.d.later_walk(tick / 30.0, tick, {}, tuple(self.pos), AHEAD, "gap")
            self.move(tick)
            if self.d.s["passed"]:
                return self
        raise AssertionError((self.pos, self.jumps, self.logs))


@check
def later_jump_with_a_run_up():
    """It comes over from the run, with the button pressed just before the edge, even if somebody holds it up
    until tick 260."""
    with made_up_level(Gap.WAIT):
        for blocked in (0, 260):
            w = Gap(blocked).cross()
            assert w.pos[0] > 13.8 and 9.3 < w.jumps[-1] < 10.0, (blocked, w.pos, w.jumps, w.logs)


@check
def projection_on_short_steps():
    """Check the projection of the unit's position onto a route segment.
    The calculation uses a minimum horizontal length of 1e-6 even for a shorter segment.
    For a segment at least 1e-6 long horizontally, a position beyond the endpoint projects onto that endpoint."""
    d, _, _ = a_driver()
    w = {}
    b = WayPlace(5e-7, 0, 0, "walk")
    assert not d.left_the_way(1, b[:3], "goal", w, ORIGIN, b)
    assert w["along"] == 0.25 and math.isclose(w["off"], 3.75e-7)
    assert not d.left_the_way(2, (2, 1, 0), "goal", w, ORIGIN, AHEAD)
    assert w["along"] == 1.0 and w["off"] == math.sqrt(2)


@check
def final_jump_samples():
    """Follow the last hop until its wait expires, including looks before the crouch."""
    from tests.common import sample_orders

    def replay(gaps):
        d = OneWay().d
        w = d.s["later_way"] = on_a_way(WAY[:1])
        tick = 100
        for gap in (0,) + gaps:
            tick += gap
            d.later_go(tick / 30., tick, {}, ORIGIN, AHEAD, 1, {"point": ORIGIN})
            if tick >= 200:
                assert d.s["later_way"] is None
                return None
            assert d.s["later_way"] is w and w["until"] == 200, "jump canceled at %d" % tick
        return tick
    with made_up_level(UP):
        sample_orders((4, 20, 40, 100), 5, replay)
