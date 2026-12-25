"""A campaign for two and more: the other players, and flights."""
import argparse
import math
import struct

from driver import conditions, geometry, later_rides, levels, other_player, shared_campaign, watches
from driver.levels import later, level3, level7
from tests.common import check, line, load_drive

SECOND = watches.other_specs(2)         # what is read of the second player


@check
def second_player_walks_after_the_first():
    """On a made-up floor: the second player goes round a wall by the way the first one went, waits near the
    first and in a scene, hops where it is held, takes no notice of a set back, and is told of when it falls, comes
    back or is put somewhere."""

    def world(steps, first, wall=lambda a, b: False, plays=lambda t: True, own=(0.0, 0.0, 0.0), faces=(0.0, 1.0, 0.0),
              ticks=lambda t: t, **more):
        sent, logs, at, stick, seen = [], [], own, (0.0, 0.0), []
        two = other_player.OtherPlayer(sent.append, logs.append, 2)
        for t in range(0, steps, 4):
            own_ = own if callable(own) else None
            at = own_(t, at) if own_ else at
            reads = {SECOND.index: 0xffffffff - (1 << 32) if at is None else 0x12340005,
                     SECOND.place: at and struct.pack("<3f", *at),
                     SECOND.facing: struct.pack("<3f", *faces)}
            del sent[:]
            two.look(t / 30.0, ticks(t), reads, first(t), plays(t), **more)
            for l in [l for lines in sent for l in lines]:
                w = l.split()
                assert w[1:3] == ["pad", "2"], l            # (never a line for the first player's gamepad)
                if w[3] == "stick":
                    stick = float(w[5]), float(w[6])
                else:
                    seen.append((t, l))
            if at is not None and not own_:
                dx, dy = faces[1] * stick[0] + faces[0] * stick[1], -faces[0] * stick[0] + faces[1] * stick[1]
                to = (at[0] + 0.26 * dx, at[1] + 0.26 * dy, 0.0)
                # (what stops it lets it slide along, as the game does)
                at = next((q for q in (to, (to[0], at[1], 0.0), (at[0], to[1], 0.0)) if not wall(at, q)), at)
            two.path = getattr(two, "path", []) + [at]
        return two, logs, seen, stick
    # (a wall at x 6 up to y 8: the first player's way goes round its end)
    go = lambda t: (min(0.06 * t, 5.0), 0.0, 0.0) if t < 100 else (5.0, min(0.06 * (t - 100), 10.0),
                                                                   0.0) if t < 280 else (min(5.0 + 0.06 * (t - 280),
                                                                                             12.0), 10.0, 0.0)
    wall = lambda a, b: (a[0] < 6.0) != (b[0] < 6.0) and b[1] < 8.0
    for faces in ((0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (-0.6, -0.8, 0.1)):
        two, logs, seen, stick = world(1200, go, wall, faces=faces)
        assert math.dist(two.own, (12.0, 10.0, 0.0)) < other_player.CLOSE and stick == (0.0, 0.0) and not seen, \
                (faces, two.own, stick, seen)
        assert two.falls == two.puts == 0, two.words()
    # a ramp that turns back over its own foot: up by its far end, not straight at the place overhead
    up = lambda x, y: 0.06 * x if y < 0.25 else 0.5 + 0.06 * (8.0 - max(x, 0.0))
    path = [(0.5 * k, 0.0) for k in range(17)] + [(8.0 - 0.5 * k, 0.4) for k in range(27)]
    two, sent = other_player.OtherPlayer(lambda lines: sent.extend(lines), lambda text: None, 2), []
    for x, y in path:
        two.look(0.0, 100, {SECOND.index: 5, SECOND.place: struct.pack("<3f", 0.0, 0.0, 0.0),
                            SECOND.facing: struct.pack("<3f", 1.0, 0.0, 0.0)}, (x, y, up(x, y)))
    assert len(two.trail) >= 15 and two.trail[0][2] < 0.1 and sent[-1] == "+0 pad 2 stick left 0.00 1.00", \
            (two.trail[:3], sent[-2:])
    # fallen off a ramp onto the floor below: not after the places overhead, but on where the trail comes down to that
    # floor
    two = other_player.OtherPlayer(lambda lines: None, lambda text: None, 2)
    ramp = [(0.0, 1.0 * k, -0.3 * k) for k in range(11)] + [(1.0 * k, 10.0, -3.0) for k in range(1, 6)]
    for k in range(200):
        two.look(k * 0.13, 4 * k, {SECOND.index: 5, SECOND.place: struct.pack("<3f", 1.0, 2.0, -3.0),
                                   SECOND.facing: struct.pack("<3f", 1.0, 0.0, 0.0)}, ramp[min(k, 15)])
        if k == 20:
            assert two.trail[0] == ramp[0], two.trail
    assert abs(two.trail[0][2] + 3.0) < other_player.LEVEL and two.trail[0][1] >= 9.0, two.trail
    # a scene: the stick let go, and on afterwards; a curb that holds it: a hop, and another only later
    two, _, _, stick = world(600, lambda t: (20.0, 0.0, 0.0), plays=lambda t: t < 60)
    assert stick == (0.0, 0.0) and 1.0 < two.own[0] < 6.0, two.own
    two, _, seen, _ = world(400, lambda t: (20.0, 0.0, 0.0), wall=lambda a, b: b[0] > 3.0)
    assert 2 <= len(seen) <= 6 and all("tap a-button" in l for _, l in seen) and \
            min(b[0] - a[0] for a, b in zip(seen, seen[1:])) > other_player.HOP, seen
    # near one that goes on it keeps its distance, and comes right up to one that stands: some of the levels' scripts
    # wait for both in a volume
    for ends, least, most in ((400, 0.0, other_player.CLOSE), (10000, 1.8, other_player.NEAR + 0.6)):
        two, _, _, stick = world(600, lambda t: (0.03 * min(t, ends), 0.0, 0.0))
        assert least <= math.dist(two.own, two.first) <= most and (stick == (0.0, 0.0) or ends > 600), \
                (ends, two.own, two.first, stick)
    two, _, _, stick = world(600, lambda t: (min(0.03 * t, 12.0), 0.0, 0.0), close=False)
    assert 1.8 <= math.dist(two.own, two.first) <= other_player.NEAR + 0.6 and stick == (0.0, 0.0), \
            "in the way of one that searches"
    # (and out of its way where it had come right up to it before, with a wall behind it too)
    for wall in (lambda a, b: False, lambda a, b: b[0] < -0.5):
        two, _, _, stick = world(600, lambda t: (0.6, 0.0, 0.0), wall=wall, close=False)
        assert other_player.ROOM <= math.dist(two.own, two.first) <= other_player.NEAR and stick == (0.0, 0.0), \
                (two.own, stick)
    # a post in the straight line, which no hop gets it over: round it by steps to the sides,
    # whichever side it is wider on
    for low, high in ((-0.4, 2.0), (-2.0, 0.4)):
        post = lambda a, b: 3.0 < b[0] < 3.6 and low < b[1] < high
        two, logs, _, _ = world(1200, lambda t: (min(0.066 * t, 12.0), 0.0, 0.0), wall=post)
        assert math.dist(two.own, (12.0, 0.0, 0.0)) < other_player.NEAR + 0.5, (low, two.own, logs)
    # and a place of the trail that nobody gets to (the first one was thrown there): left out after a while, and told
    odd = lambda t: (0.066 * t, 0.0, 0.0) if t < 60 else (4.0, 4.0,
                                                          0.0) if t < 72 else (min(6.0 + 0.066 * (t - 72),
                                                                                   12.0), 0.0, 0.0)
    pen = lambda a, b: math.dist(b[:2], (4.0, 4.0)) < 1.5
    two, logs, _, _ = world(1800, odd, wall=pen)
    assert math.dist(two.own, (12.0, 0.0, 0.0)) < other_player.NEAR + 0.5 and any("next places" in l for l in logs), \
            (two.own, logs)
    # a fall, the return beside the first, and a script that puts it on ahead: told, and counted
    def fate(t, at):
        return None if 100 <= t < 220 else (0.0, 0.0, 0.0) if t < 100 else (29.0, 0.0, 0.0) if t < 400 else (
                60.0, 0.0, 0.0)
    two, logs, _, _ = world(600, lambda t: (30.0, 0.0, 0.0) if t < 400 else (61.0, 0.0, 0.0), own=fate)
    text = "\n".join(logs)
    assert (two.falls, two.puts) == (1, 1) and "no unit (1 so far)" in text and \
            "has a unit, 120 ticks after it had none, 1.0 from the first" in text and \
        "was put 31 away, 1.0 from the first" in text, (two.words(), logs)
    # the level set back: what was walked before is no trail any more, and nothing is read as a fall
    two, logs, _, _ = world(600, lambda t: (0.05 * (t % 300), 0.0, 0.0), ticks=lambda t: 1000 + t % 300)
    assert two.falls == 0 and len(two.trail) < 40, (two.words(), len(two.trail))
    # (and with both of them fallen before it)
    two, logs, _, _ = world(600, lambda t: (0.0, 0.0, 0.0), ticks=lambda t: 1000 + t % 300, own=lambda t,
                            at: None if 200 <= t < 300 else (0.0, 1.0, 0.0))
    text = "\n".join(logs)
    assert (two.falls, two.puts) == (1, 0) and \
            "the second player has a unit, the level begun or set back, 1.0 from the first" in text and \
            "after it had none" not in text, logs
    # without a unit for the first player it stands, and places that cannot be read are no places
    two, _, _, stick = world(200, lambda t: None)
    assert stick == (0.0, 0.0) and two.own == (0.0, 0.0, 0.0)
    assert watches.triple((0.0, float("nan"), 1.0)) is None and watches.triple(None) is None
    drive = load_drive()
    assert SECOND.index.endswith("->0x248") and SECOND.offer.endswith("->0x114"), SECOND
    # the third and the fourth: each its own record, unit, gamepad and name, as many as the players option says
    for pad, name, record, offer in ((3, "third", 0x464, 0x1a8), (4, "fourth", 0x680, 0x23c)):
        w, sent, logs = watches.other_specs(pad), [], []
        assert w.index.endswith("->0x%x" % record) and w.offer.endswith("->0x%x" % offer) and not set(w) & set(SECOND), w
        other_player.OtherPlayer(sent.extend, logs.append, pad).look(
            0.0, 100, {w.index: 5, w.place: struct.pack("<3f", 0.0, 0.0, 0.0),
                       w.facing: struct.pack("<3f", 1.0, 0.0, 0.0)}, (9.0, 0.0, 0.0))
        assert sent == ["+0 pad %d stick left 0.00 1.00" % pad] and "the %s player has a unit" % name in logs[0], \
                (sent, logs)
    assert all(w in drive.WATCHES for pad in (2, 3, 4) for w in watches.other_specs(pad))
    for players in (2, 3, 4):
        d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None, opts=drive.parse_opts(["players=%d" % players]))
        assert [other.pad for other in d.beside_me()] == list(range(2, players + 1))
    for bad in ("1", "5", "two"):
        try:
            drive.parse_opts(["players=" + bad])
            raise AssertionError("taken: players=%s" % bad)
        except ValueError:
            pass
    # the driver lets it come close but where the first one searches, and there too in the volumes that wait for both
    assert set(g for g in levels.FOR_BOTH if g < 1000) - {23} <= set(level3.GOALS)
    d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=shared"]))
    asked = []
    d.memory, d.play, d.moving = lambda address, size: None, lambda *more: None, lambda *more: None
    d.followers = [argparse.Namespace(look=lambda *more, **how: asked.append(how["close"]), words=lambda: "", pad=2)]
    for n, (goal, search, room) in enumerate(((13, None, -1000), (13, {"goal": 13}, -1000), (26, {"goal": 26}, -1000),
                                              (22, None, -1000), (13, None, 3115), (13, None, 3000))):
        # (the menus are forgotten at a level's start)
        d.s.update(lvl=1.0, play=1.0, goal=level3.GOALS.index(goal), passed=[], search=search, needs_room=room)
        d.sample(100.0 + n, 3000 + 30 * n, {watches.VOLUMES: level3.VOLUMES,
                                            watches.PLACE: struct.pack("<3f", 60.5, -9.2, 7.0), watches.SCENE: 0,
                                            watches.FACING: struct.pack("<3f", 1.0, 0.0, 0.0),
                                            watches.GAME_STATE: watches.CAMPAIGN_STATE})
    assert asked == [True, False, True, True, False, True], asked


@check
def second_player_rides_and_waits_with_the_first():
    """The second player on a made-up floor takes a seat beside the first one, whichever side of the vehicle has it,
    gives a vehicle without one up, gets out when it is left behind in it, and goes right into a volume that waits for
    both; the first one stands there until it is in, and in its vehicle until it sits."""
    drive = load_drive()

    def ride(door, at=(-5.0, 1.0, 0.0), leaves=None, steps=3000, seats=None, view=0.0):
        """The vehicle 2.0 round stands at (3, 0), its front along x; its seat is offered within 40 degrees of the side
        door, to one that looks so far beside its middle."""
        sent, logs, stick, face, sits, held, turning = [], [], (0.0, 0.0), 90.0, None, None, 0.0
        two = other_player.OtherPlayer(sent.append, logs.append, 2)
        car = {"handle": 0x50007, "seat": 0, "place": (3.0, 0.0, 0.0), "forward": (1.0, 0.0, 0.0), "seats": seats}
        for t in range(0, steps, 4):
            here = at if sits is None else (0.1, 0.4, 0.2)
            reads = {SECOND.index: 5, SECOND.place: struct.pack("<3f", *here),
                     SECOND.facing: struct.pack("<3f", math.cos(math.radians(face)),
                                                       math.sin(math.radians(face)), 0.0),
                     SECOND.ride: 0xffffffff if sits is None else car["handle"], SECOND.seat: 0xffff
                     if sits is None else sits, SECOND.ride_place: struct.pack("<3f", *car["place"])}
            way, looks = math.degrees(math.atan2(at[1], at[0] - 3.0)), \
                    (math.degrees(math.atan2(-at[1], 3.0 - at[0])) - face + 180.0) % 360.0 - 180.0
            offered = sits is None and door is not None and abs((way - door + 180.0) % 360.0 - 180.0) < 40.0 and \
                    abs(looks - view) < 25.0 and math.dist(at[:2], (3.0, 0.0)) < 1.5
            reads[SECOND.offer] = 1 << 16 | 5 if offered else 0
            del sent[:]
            off = leaves is not None and t >= leaves
            two.look(t / 30.0, t, reads, car["place"] if not off else (9.0, 0.0, 0.0), car=None if off else car,
                     turn=lambda side, up: ((side, 0.0), 4))
            for l in [l for lines in sent for l in lines]:
                w = l.split()
                assert w[1:3] == ["pad", "2"], l
                if w[3:5] == ["stick", "left"]:
                    stick = float(w[5]), float(w[6])
                elif w[3:5] == ["stick", "right"] and w[0] == "+0":
                    face += float(w[5])
                elif w[3:5] == ["press", "x-button"]:
                    if sits is not None:
                        sits, at = None, (3.0, 1.6, 0.0)
                        continue
                    assert offered, (t, "pressed for nothing")
                    sits = 1
            if sits is None:
                f = math.cos(math.radians(face)), math.sin(math.radians(face))
                to = (at[0] + 0.26 * (f[1] * stick[0] + f[0] * stick[1]),
                      at[1] + 0.26 * (-f[0] * stick[0] + f[1] * stick[1]), 0.0)
                free = lambda q: math.dist(q[:2], (3.0, 0.0)) >= 1.0
                at = next((q for q in (to, (to[0], at[1], 0.0), (at[0], to[1], 0.0)) if free(q)), at)
        return two, logs, sits, at
    for door in (90, -90, 180, 0):
        two, logs, sits, _ = ride(door)
        assert sits == 1 and two.sits[:2] == (0x50007, 1) and any("sits in seat 1 of the first one's vehicle" in l
                                                                  for l in logs), (door, logs)
        assert not two.comes(0x50007, (3.0, 0.0, 0.0)) and "in seat 1 at" in two.words()
    for view in (50.0, -50.0):          # (the seat's marker lies beside the middle)
        two, logs, sits, _ = ride(-90, view=view)
        assert sits == 1, (view, logs)
    two, logs, sits, _ = ride(90, seats=1)          # (one with one seat is not gone to at all)
    assert sits is None and two.refused == [0x50007] and [l for l in logs if "one seat" in l] and \
            not [l for l in logs if "goes to" in l], logs
    two, logs, sits, _ = ride(None)
    assert sits is None and two.refused == [0x50007] and not two.comes(0x50007, (3.0, 0.0, 0.0)) and \
            sum("no seat" in l for l in logs) == 1, logs
    two, logs, sits, at = ride(90, leaves=2000)
    assert sits is None and any("is out of its seat" in l for l in logs) and \
            math.dist(at, (9.0, 0.0, 0.0)) < other_player.NEAR + 0.5, (logs, at)
    # a vehicle's seats: those to board it from and those that no player may take are not a comrade's (flags as
    # three of the game's have them)
    d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None)
    for flags, seats in (((0x48014, 0x1070, 0x800, 0x800), 2), ((0x8801c, 0x10270, 0x10270, 0x800), 1),
                         ((0x8014, 0x801), 1)):
        d.memory = lambda at, size: b"".join(struct.pack("<I", f) + bytes(watches.SEAT_SIZE - 4)
                                             for f in flags) if (at, size) == (0x9000,
                                                                               watches.SEAT_SIZE * len(flags)) else None
        assert d.seats_for_players({watches.RIDE_ROOM[1]: len(flags), watches.RIDE_ROOM[2]: 0x9000}) == seats, flags
    assert d.seats_for_players({}) is None
    # a volume 1.0 long that the first one stands at the near end of: the second goes into it
    # beside it, not up to its back
    two, stick, at = other_player.OtherPlayer(lambda lines: sent.extend(lines), lambda text: None, 2), (0.0, 0.0), \
            (0.0, 0.0, 0.0)
    b = (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (4.9, -2.0, -1.0), (1.0, 4.0, 3.0)
    for t in range(0, 900, 4):
        sent = []
        two.look(t / 30.0, t, {SECOND.index: 5, SECOND.place: struct.pack("<3f", *at),
                               SECOND.facing: struct.pack("<3f", 1.0, 0.0, 0.0)}, (5.0, 0.0, 0.0), into=b)
        for l in sent:
            stick = (float(l.split()[5]), float(l.split()[6])) if "stick left" in l else stick
        to = at[0] + 0.26 * stick[1], at[1] - 0.26 * stick[0], 0.0
        at = next((q for q in (to, (to[0], at[1], 0.0), (at[0], to[1], 0.0))
                   if math.dist(q, (5.0, 0.0, 0.0)) >= 0.6), at)
    assert geometry.inside(at, b), at
    # the first one in it: it stands until the second has been in for some ticks, once; or for so long
    # at the most, and not alone
    n = 6000 + 27
    reads = dict((watches.box_spec(27, f), struct.pack("<3f", *v))
                 for f, v in zip(watches.BOX_FIELDS, ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (4.9, -2.0, -1.0),
                                                      (1.0, 4.0, 3.0))))
    assert n in levels.FOR_BOTH and geometry.box(reads, 27) is not None
    for comes, most in ((300, 300 + shared_campaign.BOTH_FOR + 8), (10 ** 6, shared_campaign.BOTH_MOST + 8)):
        logs = []
        d = drive.Driver(lambda lines: 1, lambda: "", logs.append, opts=drive.parse_opts(["menus=shared"]))
        d.s.update(later=112, level=9)
        two, = d.beside_me()
        assert not d.both(1.0, 1000, reads, (0.0, 0.0, 0.0))
        t = 0
        while t < 4000:
            two.own = (0.0, 0.0, 0.0) if t < comes else (5.2, 1.0, 0.0)
            if not d.both(t / 30.0, 1000 + t, reads, (5.0, 0.0, 0.0)):
                break
            assert d.s["both_now"] is not None
            t += 4
        assert most - 16 <= t <= most and not d.both(200.0, 9000, reads, (5.0, 0.0, 0.0)) and \
                d.s["both_now"] is None, (t, logs)
    d.o["menus"] = "new:easy"
    d.s.pop("both_seen")
    assert not d.both(1.0, 1000, reads, (5.0, 0.0, 0.0)), "one player waits for nobody"


@check
def flights_for_one_and_for_two():
    """A later level's flight on made-up air: into the seat of a parked vehicle once the game offers it, over the line's
    places, to and fro at its end until what is waited for has come, down and out at the landing. With two players the
    first one waits beside the first vehicle until the second sits in it, takes the next, and the second flies after it,
    comes down beside it and gets out."""
    drive = load_drive()
    line = ((0.0, 0.0, 2.0), (0.0, 30.0, 12.0), (40.0, 60.0, 16.0))
    level = {"name": "made up", "thousand": 90000, "friends": (), "switches": (), "goals": ("air", "over"), "waits": {
        "air": (("take", (5, 6), ("seated",)), ("fly", line, ("dropped",), ("global", 7)),
                ("land", (line[-1], (70.0, 60.0, 1.0)), ("afoot",)))}}

    class Unit:
        """One player: on foot 0.26 a sample along its stick, in its seat 1.2 the way it looks."""
        def __init__(self, at):
            self.at, self.yaw, self.pitch, self.stick, self.car, self.upon = list(at), 0.0, 0.0, (0.0, 0.0), None, 0
            self.until = None

        def ahead(self):
            y, p = math.radians(self.yaw), math.radians(self.pitch)
            return math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p)

        def move(self):
            f, flat = self.ahead(), (math.cos(math.radians(self.yaw)), math.sin(math.radians(self.yaw)))
            if self.car is not None:
                self.at = [a + 1.2 * self.stick[1] * v for a, v in zip(self.at, f)]
                self.at[2] = max(self.at[2], 0.5)
                self.car[:] = self.at
            else:
                self.at = [self.at[0] + 0.26 * (flat[1] * self.stick[0] + flat[0] * self.stick[1]),
                           self.at[1] + 0.26 * (-flat[0] * self.stick[0] + flat[1] * self.stick[1]), 0.0]
                self.upon += any(math.dist(self.at[:2], c[:2]) < 0.7 for c in cars.values())

    cars = {}

    def fly(two, thrown=None, door=None):
        """door: the side its seat is offered from, in degrees from its front (any, when None)."""
        cars.clear()
        cars.update({5: [3.0, 0.0, 0.5], 6: [3.0, 12.0, 0.5]})
        one, other, now, logs, set_at, landed = Unit((0.0, -3.0, 0.0)), Unit((-1.0, -3.0, 0.0)), [0], [], [None], []
        taken = lambda place: any(u.car is place for u in (one, other))

        def offer(u):
            # (its front along y)
            side = lambda c: (math.degrees(math.atan2(u.at[1] - c[1], u.at[0] - c[0])) - 90.0 - (door or 0.0) +
                              180.0) % 360.0 - 180.0
            return 1 if u.car is None and any(0.7 < math.dist(u.at[:2], c[:2]) < 1.6 and not taken(c) and
                                              (door is None or abs(side(c)) < 20.0) for c in cars.values()) else 0

        def send(lines):
            for l in lines:
                w = l.split()
                u = other if w[1:3] == ["pad", "2"] else one
                w = w[3:] if u is other else w[1:]
                due = l.split()[0]
                if due != "+0":
                    if due.endswith("t") and w == ["stick", "left", "0", "0"]:
                        u.until = now[0] + int(due[1:-1])       # (a push's own end)
                    continue
                if w[:2] == ["stick", "left"]:
                    u.stick, u.until = (float(w[2]), float(w[3])), None
                elif w[:2] == ["stick", "right"]:
                    u.yaw, u.pitch = u.yaw - float(w[2]), max(-80.0, min(80.0, u.pitch + float(w[3])))
                elif w[:2] == ["press", "x-button"]:
                    if u.car is not None:
                        landed.append((u is other, tuple(u.at)))
                        u.car = None
                    elif offer(u):
                        u.car = min((c for c in cars.values() if not taken(c)), key=lambda c: math.dist(c, u.at))
                        u.at, u.climbed = list(u.car), u.upon
            return 1
        d = drive.Driver(send, lambda: "", logs.append, opts=drive.parse_opts(["menus=shared"] if two else []))
        d.look = type("Look", (), {"push": lambda self, x, y, least, held=None: ((x, y), least),
                                   "stick": staticmethod(lambda x, y: (x, y)), "deflection": lambda self, k, e, t,
                                   held=0.0: e})()
        d.look_to = lambda *a, **k: False
        d.stick_of_other = lambda side, up: ((-side, up), 2)
        d.running_pace = lambda: 30.0
        d.later_go = lambda seconds, tick, reads, pos, fw, key, to: d.push(pos, fw, to["point"], 6, tick, "later")
        later.LEVELS[4] = level
        d.later_begin(1.0, 100, 4, tuple(one.at))
        most, seen, left = 0.0, [], 0
        for tick in range(104, 12000, 4):
            now[0] = tick
            reads = {later_rides.OFFER: 5 if offer(one) else 0,
                     conditions.global_place(7): int(set_at[0] is not None and tick - set_at[0] > 900)}
            for n, c in cars.items():
                handle, place, ahead = watches.parked_specs(n)
                reads.update({handle: 0x50000 + n, place: struct.pack("<3f", *c),
                              ahead: struct.pack("<3f", 0.0, 1.0, 0.0)})
            seat = lambda u: next((0x50000 + n for n, c in cars.items() if c is u.car), None)
            d.s["seat"] = {"handle": seat(one), "seat": 0, "place": tuple(one.at),
                           "forward": (0.0, 1.0, 0.0)} if one.car is not None else None
            d.s["view"], goal = (one.yaw, one.pitch), d.goals[d.s["goal"]]
            if goal == "over" and (not two or other.car is None):
                left += 4
                if left > (1200 if two else 0):         # (nor does it get into its vehicle again)
                    break
            if thrown is not None and tick >= thrown and one.car is not None:
                one.car, thrown = None, None
                one.at = [2.0, 8.0, 0.0]
                cars[6][:] = 3.0, 12.0, 0.5
                continue
            if two:
                mine = {SECOND.index: 9, SECOND.place: struct.pack("<3f", *other.at),
                        SECOND.facing: struct.pack("<3f", *other.ahead()), SECOND.ride: seat(other) or
                        0xffffffff, SECOND.seat: 0xffff if other.car is None else 0,
                        SECOND.ride_place: struct.pack("<3f", *other.at), SECOND.offer: 5
                        if offer(other) else 0}
                d.beside_me()[0].look(tick / 30.0, tick, mine, tuple(one.at), car=d.s.get("other_car") or d.s["seat"],
                                   turn=d.stick_of_other, flight=d.flight(tick))
            if goal != "over" and not d.later_air(tick / 30.0, tick, reads, tuple(one.at), one.ahead()):
                d.later_walk(tick / 30.0, tick, reads, tuple(one.at), one.ahead(), goal)
            for u in (one, other):
                if u.until is not None and tick >= u.until:
                    u.stick, u.until = (0.0, 0.0), None
                u.move()
            if one.car is not None:
                most = max(most, min(math.dist(one.at, d.along(line, k, one.at, 0.0)) for k in (1, 2))
                           if set_at[0] is None else 0.0)
                if math.dist(one.at, line[-1]) < 6.0 and set_at[0] is None:
                    set_at[0] = tick
                if set_at[0] is not None and tick - set_at[0] < 900:
                    seen.append(tuple(one.at))
        return d, one, other, landed, most, seen, logs, tick
    try:
        for two in (False, True):
            d, one, other, landed, most, seen, logs, tick = fly(two)
            assert d.goals[d.s["goal"]] == "over" and one.car is None, (two, one.at, logs[-8:])
            assert most < 8.0 and all(math.dist(p, line[-1]) < 60.0 for p in seen) and len(seen) > 200, \
                    (two, most, len(seen))
            where = [p for o, p in landed if not o]
            assert len(where) == 1 and math.dist(where[0][:2], (70.0, 60.0)) < 2.6 and where[0][2] < 3.3, (two, landed)
            if two:
                assert [p for o, p in landed if o] and other.car is None and \
                        math.dist(other.at[:2], one.at[:2]) < 4.0, (landed, other.at, one.at, logs[-8:])
                assert any("goes to its own vehicle" in l for l in logs) and \
                        any("flies after the first" in l for l in logs), logs
                assert d.second.falls == 0
        # offered from one side only, whichever: round the vehicle to it, never over it
        for door in later_rides.SIDES:
            d, one, other, landed, most, seen, logs, tick = fly(False, door=door)
            assert d.goals[d.s["goal"]] == "over" and not one.climbed, (door, one.climbed, one.at, logs[-6:])
        # thrown out on the way: into a vehicle again
        d, one, other, landed, most, seen, logs, tick = fly(False, thrown=560)
        assert d.goals[d.s["goal"]] == "over" and len([l for l in logs if "the seat is offered" in l]) == 2 and \
                any("out of the vehicle on the way" in l for l in logs), logs
    finally:
        later.LEVELS.pop(4, None)
    # what the second one is told of the first one's flight: from the very sample in which the seventh level's scene has
    # put both into their vehicles, for some time after it is over, and no longer
    d = drive.Driver(lambda lines: 1, lambda: "", lambda text: None)
    assert d.flight(5000) is None
    d.s.update(level=7, goal=level7.GOALS.index("scene7"), seat={"handle": 1, "seat": 0})
    assert d.flight(5000) == "on"
    d.s.update(goal=level7.GOALS.index("land7"), seat=None, in_flight=6000)
    assert [d.flight(t) for t in (5990, 6000, 8900, 9001)] == [None, "over", "over", None]
    d.s["seat"] = {"handle": 1, "seat": 0}
    assert d.flight(6010) == "on"
