"""Test how extra players follow the first player in a shared campaign.
Start with Follower for walking and Rider for taking a seat. Most tests use the second player.
The tests also check the third and fourth players' controls and when the first player waits for the second."""
import argparse
import math
import struct

from driver import geometry, levels, other_player, shared_campaign, watches
from driver.levels import level3
from driver.pace import TICKS_PER_SECOND
from tests.common import (AHEAD, AVAILABLE_SEAT, NINTH_LEVEL_VOLUMES, NO_SEAT, ORIGIN, SECOND, WALK_STEP, a_driver,
                          box_reads, check, check_bad_options, facing, load_drive, player_reads, walk_of)
from tests.driver_levels import level_reads

STILL = (0.0, 0.0)          # the stick let go


def step_from(at, stick, faces, free):
    """Where a unit's stick takes it from a place: what stops it lets it slide along, as the game does."""
    # Converting the facing vector to yaw for worlds.walked can turn a zero component into a small sideways step.
    dx, dy = faces[1] * stick[0] + faces[0] * stick[1], -faces[0] * stick[0] + faces[1] * stick[1]
    to = at[0] + WALK_STEP * dx, at[1] + WALK_STEP * dy, 0.0
    return next((q for q in (to, (to[0], at[1], 0.0), (at[0], to[1], 0.0)) if free(q)), at)


def second_pad_commands(batches, error_prefix=""):
    """Check that each command targets gamepad 2 and yield its line and fields in send order."""
    for batch in batches:
        for line in batch:
            fields = line.split()
            assert fields[1:3] == ["pad", "2"], error_prefix + line
            yield line, fields


class Follower:
    """Simulate the second player on a floor and sample the driver every four ticks.
    t counts elapsed simulation ticks. ticks(t) gives the game's tick count, which can go backward.
    first(t) gives the first player's position. wall(a, b) returns True if a step from a to b is blocked.
    If supplied, own(t, at) sets the second player's position regardless of the stick. None means no unit.
    plays(t) returns True during play and False during a scene."""

    def __init__(self, first, wall=lambda a, b: False, own=None, plays=lambda t: True, faces=(0.0, 1.0, 0.0),
                 ticks=lambda t: t, **more):
        self.first, self.wall, self.own, self.plays, self.ticks = first, wall, own, plays, ticks
        self.faces, self.more = faces, more
        self.sent, self.logs, self.at, self.stick, self.presses = [], [], ORIGIN, STILL, []
        self.two = other_player.OtherPlayer(self.sent.append, self.logs.append, 2)

    def run(self, ticks):
        for t in range(0, ticks, 4):
            self.at = self.own(t, self.at) if self.own else self.at
            reads = player_reads(self.at or ORIGIN, self.faces)
            if self.at is None:
                reads.update({SECOND.index: -1, SECOND.place: None})
            del self.sent[:]
            self.two.look(t / TICKS_PER_SECOND, self.ticks(t), reads, self.first(t), self.plays(t), **self.more)
            for line, fields in second_pad_commands(self.sent, "a line for the first player's gamepad: "):
                if fields[3] == "stick":
                    self.stick = walk_of(*fields[5:])
                else:
                    self.presses.append((t, line))
            if self.at is not None and not self.own:
                self.at = step_from(self.at, self.stick, self.faces, lambda q: not self.wall(self.at, q))
        return self

    def apart(self):
        """Distance between the players at the last sample, before the step."""
        return math.dist(self.two.own, self.two.first)

    def told(self, *words):
        return all(any(w in l for l in self.logs) for w in words)


WALK = 0.066                # how far a first player goes along x in a tick


def walks_to(x, speed=WALK):
    """A first player who walks along x to a place."""
    return lambda t: (min(speed * t, x), 0.0, 0.0)


def stands_at(x):
    return lambda t: (x, 0.0, 0.0)


@check
def third_and_fourth():
    """Each has a record, a unit, a gamepad and a name of its own; there are as many as the players option says."""
    for pad, name, record, offer in ((3, "third", 0x464, 0x1a8), (4, "fourth", 0x680, 0x23c)):
        specs, sent, logs = watches.other_specs(pad), [], []
        assert specs.index.endswith("->0x%x" % record) and specs.offer.endswith("->0x%x" % offer), specs
        assert not set(specs) & set(SECOND), specs
        reads = player_reads(ORIGIN, specs=specs)
        other_player.OtherPlayer(sent.extend, logs.append, pad).look(0.0, 100, reads, (9.0, 0.0, 0.0))
        assert sent == ["+0 pad %d stick left 0.00 1.00" % pad], sent
        assert "the %s player has a unit" % name in logs[0], logs
    for players in (2, 3, 4):
        d, _, _ = a_driver(["players=%d" % players])
        assert [other.pad for other in d.make_followers()] == list(range(2, players + 1))
    check_bad_options(("players=1", "players=5", "players=two"))


@check
def second_goes_round_a_wall():
    """A wall at x 6 up to y 8: round its end by the way the first one went, however the second one looks."""
    def first(t):
        if t < 100:
            return min(0.06 * t, 5.0), 0.0, 0.0
        if t < 280:
            return 5.0, min(0.06 * (t - 100), 10.0), 0.0
        return min(5.0 + 0.06 * (t - 280), 12.0), 10.0, 0.0
    for faces in ((0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (-0.6, -0.8, 0.1)):
        w = Follower(first, lambda a, b: (a[0] < 6.0) != (b[0] < 6.0) and b[1] < 8.0, faces=faces).run(1200)
        assert math.dist(w.two.own, (12.0, 10.0, 0.0)) < other_player.CLOSE and w.stick == STILL, (faces, w.two.own)
        assert not w.presses and w.two.falls == w.two.puts == 0, (w.presses, w.two.words())


def record_second_player():
    """Return the second player and a list that collects its gamepad commands in send order."""
    sent = []
    return other_player.OtherPlayer(sent.extend, lambda text: None, 2), sent


@check
def second_on_ramps():
    """Check which part of the trail the second player follows on a ramp.
    When the ramp doubles back overhead, the player aims toward the turn from the foot.
    A player already on the floor below eventually picks up the trail on that floor."""
    two, sent = record_second_player()
    for x, y in [(0.5 * k, 0.0) for k in range(17)] + [(8.0 - 0.5 * k, 0.4) for k in range(27)]:
        up = 0.06 * x if y < 0.25 else 0.5 + 0.06 * (8.0 - max(x, 0.0))
        two.look(0.0, 100, player_reads(ORIGIN), (x, y, up))
    assert len(two.trail) >= 15 and two.trail[0][2] < 0.1, two.trail[:3]
    assert sent[-1] == "+0 pad 2 stick left 0.00 1.00", sent[-2:]
    two = other_player.OtherPlayer(lambda lines: None, lambda text: None, 2)
    down = [(0.0, 1.0 * k, -0.3 * k) for k in range(11)] + [(1.0 * k, 10.0, -3.0) for k in range(1, 6)]
    for k in range(200):
        two.look(k * 0.13, 4 * k, player_reads((1.0, 2.0, -3.0)), down[min(k, 15)])
        if k == 20:
            assert two.trail[0] == down[0], two.trail
    assert abs(two.trail[0][2] + 3.0) < other_player.LEVEL and two.trail[0][1] >= 9.0, two.trail


@check
def second_at_a_deep_drop():
    """Check that the second player halves its stick push at a deep drop until less than 0.5 above the bottom.
    It runs before and after that drop and over a drop of 1.0. Each case gives the depth of the drop,
    the second player's height and x, and how far its stick is then pushed."""
    for deep, low, at, pace in ((2.9, 0.0, 0.0, 1.0), (2.9, 0.0, 3.2, 0.5), (2.9, -1.8, 4.3, 0.5),
                                (2.9, -2.9, 4.6, 1.0), (1.0, 0.0, 3.2, 1.0)):
        two, sent = record_second_player()
        for x, z in [(0.6 * k, 0.0) for k in range(7)] + [(4.0, -deep / 2), (4.4, -deep), (5.0, -deep), (9.0, -deep)]:
            two.look(0.0, 100, player_reads(ORIGIN), (x, 0.0, z))
        for x, z in ((3.2, 0.0), (at, low)) if at > 3.2 else ((at, low),):
            two.trail = [p for p in two.trail if p[0] > x or p[2] < z - 0.5]
            two.look(0.1, 104, player_reads((x, 0.0, z)), (9.0, 0.0, -deep))
        assert abs(math.hypot(*walk_of(*sent[-1].split()[-2:])) - pace) < 0.02, (deep, at, sent[-1])


@check
def second_in_a_scene():
    """It walks until a scene begins, then lets go of the stick."""
    w = Follower(stands_at(20.0), plays=lambda t: t < 60).run(600)
    assert w.stick == STILL and 1.0 < w.two.own[0] < 6.0, w.two.own


@check
def second_hops():
    """A curb that holds it: a hop, and another only later."""
    w = Follower(stands_at(20.0), lambda a, b: b[0] > 3.0).run(400)
    assert 2 <= len(w.presses) <= 6 and all("tap a-button" in l for _, l in w.presses), w.presses
    assert min(b[0] - a[0] for a, b in zip(w.presses, w.presses[1:])) > other_player.HOP, w.presses


@check
def second_under_a_jump():
    """The first one jumps on the spot and goes on. The second one that comes to stand right under that jump goes on too."""
    spot, takes_off, lands = 13 * WALK_STEP, 60, 72

    def first(t):
        if t < lands:
            return min(WALK * t, spot), 0.0, 0.73 if t >= takes_off else 0.0
        return min(4.2 + WALK * (t - lands), 9.0), 0.0, 0.0
    f = Follower(first).run(600)
    assert f.apart() < other_player.NEAR, (f.at, f.two.trail[:3])


@check
def second_keeps_its_distance():
    """Near one that goes on it keeps off, and comes right up to one that stands: some of the levels' scripts wait for
    both in a volume. A first one that searches gets room, though there is a wall behind the second."""
    w = Follower(walks_to(0.03 * 400, 0.03)).run(600)
    assert w.apart() <= other_player.CLOSE and w.stick == STILL, (w.two.own, w.two.first)
    w = Follower(walks_to(1e9, 0.03)).run(600)
    assert 1.8 <= w.apart() <= other_player.NEAR + 0.6, (w.two.own, w.two.first)
    w = Follower(walks_to(12.0, 0.03), close=False).run(600)
    assert 1.8 <= w.apart() <= other_player.NEAR + 0.6 and w.stick == STILL, "in the way of one that searches"
    for wall in (lambda a, b: False, lambda a, b: b[0] < -0.5):
        w = Follower(stands_at(0.6), wall, close=False).run(600)
        assert other_player.ROOM <= w.apart() <= other_player.NEAR and w.stick == STILL, (w.two.own, w.stick)


@check
def second_goes_round_a_post():
    """A post in the straight line, which no hop gets it over: round it by steps to the sides, whichever side it is
    wider on."""
    for low, high in ((-0.4, 2.0), (-2.0, 0.4)):
        w = Follower(walks_to(12.0), lambda a, b: 3.0 < b[0] < 3.6 and low < b[1] < high).run(1200)
        assert math.dist(w.two.own, (12.0, 0.0, 0.0)) < other_player.NEAR + 0.5, (low, w.two.own, w.logs)


@check
def second_leaves_a_place_out():
    """A place on the first player's trail that the second cannot reach is skipped and logged after a while."""
    def first(t):
        if t < 60:
            return WALK * t, 0.0, 0.0
        if t < 72:
            return 4.0, 4.0, 0.0
        return min(6.0 + WALK * (t - 72), 12.0), 0.0, 0.0

    w = Follower(first, lambda a, b: math.dist(b[:2], (4.0, 4.0)) < 1.5).run(1800)
    assert math.dist(w.two.own, (12.0, 0.0, 0.0)) < other_player.NEAR + 0.5 and w.told("next places"), w.logs


@check
def second_goes_back_to_the_foot():
    """Pushed off a ramp that the first one has gone up, onto the floor beside it, where nothing leads on: back to the
    ramp's foot by the places it came by, and up once more."""
    up = [(0.5 * k, 0.0, 0.0) for k in range(7)] + [(3.0, 0.5 * k, 0.2 * k) for k in range(1, 17)]
    two, at, fell = other_player.OtherPlayer(lambda lines: None, lambda text: None, 2), ORIGIN, False

    def free(q):
        """On the ramp not over its sides; on the floor not into it."""
        beside = abs(q[0] - 3.0) > 0.4
        if at[2] > 0.0:
            return not beside or q[1] < 0.3
        return beside or q[1] < 0.3 or at[1] < 0.3
    for n in range(1000):
        two.look(n * 0.13, 4 * n, player_reads(at), up[min(n // 4, len(up) - 1)])
        at = step_from(at, two.stick, AHEAD, free)
        if not fell and at[1] > 3.0:
            at, fell = (4.0, 3.0, 0.0), True
        at = at[:2] + (0.4 * max(at[1], 0.0) if abs(at[0] - 3.0) <= 0.4 else 0.0,)
    assert fell and math.dist(at, up[-1]) < other_player.NEAR, (at, two.trail[:2])


@check
def second_falls_and_comes_back():
    """A fall, the return beside the first, and a script that puts it on ahead: told, and counted."""
    def own(t, at):
        if 100 <= t < 220:
            return None
        if t < 100:
            return ORIGIN
        return (29.0 if t < 400 else 60.0), 0.0, 0.0
    w = Follower(lambda t: (30.0 if t < 400 else 61.0, 0.0, 0.0), own=own).run(600)
    assert (w.two.falls, w.two.puts) == (1, 1), w.two.words()
    assert w.told("no unit (1 so far)", "has a unit, 120 ticks after it had none, 1.0 from the first",
                  "was put 31 away, 1.0 from the first"), w.logs


@check
def second_after_a_set_back():
    """The level set back: what was walked before is no trail any more, and the set back counts as no fall, even
    when the second one has fallen before it."""
    def again(t):
        return 1000 + t % 300
    w = Follower(lambda t: (0.05 * (t % 300), 0.0, 0.0), ticks=again).run(600)
    assert w.two.falls == 0 and len(w.two.trail) < 40, (w.two.words(), len(w.two.trail))
    w = Follower(stands_at(0.0), ticks=again, own=lambda t, at: None if 200 <= t < 300 else (0.0, 1.0, 0.0)).run(600)
    assert (w.two.falls, w.two.puts) == (1, 0) and not w.told("after it had none"), w.logs
    assert w.told("the second player has a unit, the level begun or set back, 1.0 from the first"), w.logs


@check
def second_without_a_first():
    """With no first player or trail the second stands still. Missing and NaN positions are unreadable."""
    w = Follower(lambda t: None).run(200)
    assert w.stick == STILL and w.two.own == ORIGIN
    assert watches.triple((0.0, float("nan"), 1.0)) is None and watches.triple(None) is None
    drive = load_drive()
    assert all(w in drive.WATCHES for pad in (2, 3, 4) for w in watches.other_specs(pad))


@check
def second_goes_back_alone():
    """The first one falls ahead of it and is gone for a long time. After ALONE ticks the second one goes back to where it
    began to follow and stands there. Once the first is back beside it, it follows again."""
    falls, comes, approach = 200, 1100, walks_to(12.0)
    gone = falls + 40

    def first(t):
        if t < falls:
            return approach(t)
        if t < gone:
            return 12.0, 0.0, -2.0 * (t - falls)            # (8.0 from look to look, as if it had been put there)
        return None if t < comes else (1.0 + min(WALK * (t - comes), 9.0), 0.0, 0.0)
    ahead = Follower(first).run(gone + other_player.ALONE)
    assert ahead.at[0] > 9.0 and ahead.stick == STILL, ahead.at
    back = Follower(first).run(comes)
    assert back.at[0] < 0.6 + other_player.NEAR and back.stick == STILL and back.told("goes back over"), (back.at, back.logs)
    assert Follower(first).run(1500).at[0] > 7.0


def shared_driver():
    """Give the driver shared campaign menus and have each script write return line number 1."""
    drive = load_drive()
    return drive.Driver(lambda lines: 1, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=shared"]))


@check
def second_comes_close_when():
    """Check when the driver lets the second player come close to the first.
    The second player gives the first room to search, take a step or approach a vehicle.
    A goal or volume that waits for both players overrides that rule.
    The first check excludes volume 23 because it waits for both players but is not a goal."""
    assert {g for g in levels.FOR_BOTH if g < levels.thousand(4)} - {23} <= set(level3.GOALS)
    asked = []
    d = shared_driver()
    d.memory = d.play = d.moving = lambda *more: None
    d.followers = [argparse.Namespace(look=lambda *more, **how: asked.append(how["close"]), words=lambda: "", pad=2)]
    for n, (goal, does, needs_room, close) in enumerate((
            (13, {}, -1000, True), (13, {"search": {"goal": 13}}, -1000, False),
            (26, {"search": {"goal": 26}}, -1000, True), (22, {}, -1000, True), (13, {}, 3115, False),
            (13, {}, 3000, True), (13, {"board": {"handle": CAR}}, -1000, False))):
        # (the play of the level has begun)
        d.s.update(level_seen_at=1.0, play=1.0, goal=level3.GOALS.index(goal), passed=[], needs_room=needs_room,
                   **dict({"search": None, "board": None}, **does))
        reads = level_reads((60.5, -9.2, 7.0), level3.VOLUMES)
        reads.update({watches.SCENE: 0, watches.GAME_STATE: watches.CAMPAIGN_STATE})
        d.sample(100.0 + n, 3000 + 30 * n, reads)
        assert asked.pop() is close, (goal, does, needs_room)


# ---- the seat beside the first one

CAR = 0x50007               # the vehicle's handle
SEAT_ONE_OFFER = (1 << 16) | AVAILABLE_SEAT


class Rider:
    """Simulates the second player's attempt to take a seat beside the first in a vehicle. The seat is offered
    only near the door and facing the chosen direction. door is the side of the vehicle that has the seat, in degrees to
    the left of its front. view is how many degrees to the left of the unit's view the vehicle's middle must be.
    With no door there is no offer. leaves gives the tick
    from which the first player appears outside the vehicle and away from it, and seats gives the known seat count."""

    PLACE = (3.0, 0.0, 0.0)

    def __init__(self, door, leaves=None, seats=None, view=0.0):
        self.door, self.leaves, self.view = door, leaves, view
        self.sent, self.logs, self.stick, self.face = [], [], STILL, 90.0
        self.at, self.sits = (-5.0, 1.0, 0.0), None
        self.two = other_player.OtherPlayer(self.sent.append, self.logs.append, 2)
        self.car = {"handle": CAR, "seat": 0, "place": self.PLACE, "forward": AHEAD, "seats": seats}

    def offered(self):
        """Whether the game offers the seat to the second one where it stands and looks."""
        if self.sits is not None or self.door is None or math.dist(self.at[:2], self.PLACE[:2]) >= 1.5:
            return False
        way = geometry.bearing(self.PLACE, self.at)
        looks = geometry.half_turn(geometry.bearing(self.at, self.PLACE) - self.face)
        return abs(geometry.half_turn(way - self.door)) < 40.0 and abs(looks - self.view) < 25.0

    def reads(self):
        sits = self.sits is not None
        ahead = facing(self.face)
        # (a seated unit's own place is one in its vehicle)
        return dict(player_reads((0.1, 0.4, 0.2) if sits else self.at, ahead), **{
            SECOND.ride: CAR if sits else other_player.NOBODY, SECOND.seat: self.sits if sits else NO_SEAT,
            SECOND.ride_place: struct.pack("<3f", *self.PLACE),
            SECOND.offer: SEAT_ONE_OFFER if self.offered() else 0})

    def take(self, fields, t):
        """Apply a stick movement or a press to enter or leave the vehicle."""
        if fields[3:5] == ["stick", "left"]:
            self.stick = walk_of(*fields[5:])
        elif fields[3:5] == ["stick", "right"] and fields[0] == "+0":
            self.face += float(fields[5])
        elif fields[3:5] == ["press", "x-button"] and self.sits is not None:
            self.sits, self.at = None, (3.0, 1.6, 0.0)
        elif fields[3:5] == ["press", "x-button"]:
            assert self.offered(), (t, "pressed for nothing")
            self.sits = 1

    def run(self, ticks=3000):
        for t in range(0, ticks, 4):
            off = self.leaves is not None and t >= self.leaves
            del self.sent[:]
            self.two.look(t / TICKS_PER_SECOND, t, self.reads(), (9.0, 0.0, 0.0) if off else self.PLACE,
                          car=None if off else self.car,
                          turn=lambda side, up: ((side, 0.0), 4))
            for _, fields in second_pad_commands(self.sent):
                self.take(fields, t)
            if self.sits is None:
                ahead = facing(self.face)
                self.at = step_from(self.at, self.stick, ahead, lambda q: math.dist(q[:2], self.PLACE[:2]) >= 1.0)
        return self

    def said(self, words):
        return sum(words in l for l in self.logs)


@check
def second_takes_a_seat():
    """Take the seat beside the first player from each of four sides. Also try offers centered on a view
    50 degrees to either side of the vehicle's middle."""
    for door in (90, -90, 180, 0):
        w = Rider(door).run()
        assert w.sits == 1 and w.two.sits[:2] == (CAR, 1), (door, w.logs)
        assert w.said("sits in seat 1 of the first one's vehicle") and "in seat 1 at" in w.two.words(), w.logs
        assert not w.two.comes(CAR, Rider.PLACE)
    for view in (50.0, -50.0):
        w = Rider(-90, view=view).run()
        assert w.sits == 1, (view, w.logs)


@check
def second_goes_for_its_own():
    """Check when the second player goes to a vehicle of its own.
    It must be near the first player both directly and along the remaining trail, since a wall may separate
    them. It can keep going once it starts or go while the first player flies. It skips vehicles that are
    too far away, have no known position or are already on its list of refusals."""
    two = other_player.OtherPlayer(lambda lines: 1, lambda text: None, 2)
    own, at = {"handle": CAR, "own": True, "place": (3.0, 0.0, 0.0)}, (3.0, 6.0, 0.0)
    for first, begun, flight, goes in (((3.0, -3.0, 0.0), None, None, False), ((3.0, 1.0, 0.0), None, None, True),
                                       ((3.0, -3.0, 0.0), {"handle": CAR}, None, True),
                                       ((60.0, 0.0, 20.0), None, "on", True)):
        two.boarding = begun
        assert two.goes_for(own, at, first, flight) == goes, (first, begun, flight)
    two.boarding, two.trail = None, [(3.0 + 0.6 * k, 6.0, 0.0) for k in range(12)]
    assert not two.goes_for(own, at, (3.0, 4.0, 0.0), None), "the first one is behind a wall"
    two.trail = []
    assert not two.goes_for(own, (3.0, 14.0, 0.0), (3.0, 13.0, 0.0), None)
    assert not two.goes_for({"handle": CAR, "own": True}, at, at, None), "just out of it"
    two.refused = [CAR]
    assert not two.goes_for(own, at, at, None)


@check
def second_hops_beside_a_vehicle():
    """A player held up on the way around a vehicle hops now and then. One making progress keeps walking."""
    own = {"handle": CAR, "own": True, "place": (3.0, 0.0, 0.0), "forward": AHEAD}
    for held in (True, False):
        two, sent = record_second_player()
        for t in range(0, 200, 4):
            at = (5.0, 1.0 if held else 1.0 + 0.02 * t, 0.0)
            two.look(t / TICKS_PER_SECOND, t, player_reads(at), (4.0, 3.0, 0.0), car=own,
                     turn=lambda side, up: ((side, 0.0), 4))
        hops = sum("tap a-button" in l for l in sent)
        assert hops == (3 if held else 0), (held, hops)


@check
def second_finds_no_seat():
    """A vehicle that offers none is given up, once; one that is known to have one seat is not gone to at all."""
    w = Rider(None).run()
    assert w.sits is None and w.two.refused == [CAR] and not w.two.comes(CAR, Rider.PLACE), w.logs
    assert w.said("no seat") == 1, w.logs
    w = Rider(90, seats=1).run()
    assert w.sits is None and w.two.refused == [CAR] and w.said("one seat") and not w.said("goes to"), w.logs


@check
def second_left_in_its_seat():
    """It gets out once the first one has gone from the vehicle, and walks after it."""
    w = Rider(90, leaves=2000).run()
    assert w.sits is None and w.said("is out of its seat"), w.logs
    assert math.dist(w.at, (9.0, 0.0, 0.0)) < other_player.NEAR + 0.5, w.at


@check
def seats_for_a_comrade():
    """Check how many seats players can use in three of the game's vehicles.
    Bits 11 and 16 in the seat flags exclude boarding positions and seats closed to players.
    The examples keep the other flags from each vehicle."""
    d, _, _ = a_driver()
    for flags, seats in (((0x48014, 0x1070, 0x800, 0x800), 2), ((0x8801c, 0x10270, 0x10270, 0x800), 1),
                         ((0x8014, 0x801), 1)):
        records = b"".join(struct.pack("<I", f).ljust(watches.SEAT_SIZE, b"\0") for f in flags)
        d.memory = lambda address, size: records if (address, size) == (0x9000, len(records)) else None
        assert d.seats_for_players({watches.RIDE_ROOM[1]: len(flags), watches.RIDE_ROOM[2]: 0x9000}) == seats, flags
    assert d.seats_for_players({}) is None


# ---- left behind by a first player who flies, and volumes that wait for both

LOW, SIZE = (4.9, -2.0, -1.0), (1.0, 4.0, 3.0)          # a volume 1.0 long; the first one stands at its near end
NEAR_END = (5.0, 0.0, 0.0)


@check
def second_stays_behind():
    """With no vehicle to board the second player stays behind while the first flies and resumes walking
    once the flight is over and the first player is less than 15 units away."""
    w = Follower(walks_to(6.0)).run(300)
    stood, w.two.refused = w.two.own, [CAR]
    for t in range(304, 1200, 4):
        w.two.look(t / TICKS_PER_SECOND, t, player_reads(stood), (6.0 + 0.12 * (t - 300), 0.0, 9.0), flight="on")
    assert w.two.behind and w.two.stick == STILL and w.told("stays behind"), w.logs
    w.two.look(41.0, 1230, player_reads(stood), (110.0, 0.0, 0.0), flight="over")
    assert w.two.behind and w.two.stick == STILL
    w.two.look(42.0, 1260, player_reads(stood), (stood[0] + 9.0, 0.0, 0.0), flight="over")
    assert not w.two.behind and w.two.stick != STILL and not w.two.refused, w.two.stick


@check
def second_goes_into_the_volume():
    """Check that the second player enters the volume beside the first player.
    The first player blocks the direct path through the near end of the volume."""
    stick, at = STILL, ORIGIN
    volume = geometry.level_box(LOW, SIZE)
    two, sent = record_second_player()
    for t in range(0, 900, 4):
        del sent[:]
        two.look(t / TICKS_PER_SECOND, t, player_reads(at), NEAR_END, into=volume)
        for l in sent:
            stick = walk_of(*l.split()[5:]) if "stick left" in l else stick
        at = step_from(at, stick, AHEAD, lambda q: math.dist(q, NEAR_END) >= 0.6)
    assert geometry.inside(at, volume), at


def first_waits(d, comes):
    """Return how many ticks the first player waits in volume 27 of level 9.
    The second enters on the first sample at or after comes, if reached. Check that the first waits only once."""
    reads = box_reads({27: (LOW, SIZE)})
    two = d.make_followers()[0]
    assert not d.waits_in_shared_volume(1.0, 1000, reads, ORIGIN), "outside the volume nobody is waited for"
    for t in range(0, 4000, 4):
        two.own = ORIGIN if t < comes else (5.2, 1.0, 0.0)
        if not d.waits_in_shared_volume(t / TICKS_PER_SECOND, 1000 + t, reads, NEAR_END):
            assert not d.waits_in_shared_volume(200.0, 9000, reads, NEAR_END), "waited for once only"
            assert d.s["both_now"] is None
            return t
        assert d.s["both_now"] is not None
    raise AssertionError("it waits for ever")


@check
def first_stands_for_the_second():
    """Check that the first player waits once in the volume for the second player.
    The wait ends after both players stay inside for BOTH_FOR ticks or after BOTH_MOST ticks
    in total. A player alone never waits."""
    assert levels.thousand(9) + 27 in levels.FOR_BOTH
    for comes, most in ((300, 300 + shared_campaign.BOTH_FOR + 8), (10 ** 6, shared_campaign.BOTH_MOST + 8)):
        d = shared_driver()
        d.s.update(later=NINTH_LEVEL_VOLUMES, level=9)
        waited = first_waits(d, comes)
        assert most - 16 <= waited <= most, (comes, waited)
    d.o["menus"] = "new:easy"
    d.s.pop("both_waits")
    assert first_waits(d, 0) == 0, "one player waits for nobody"
