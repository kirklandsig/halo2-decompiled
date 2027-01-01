"""Test boarding, flying and landing in a simulated level with one or two players.

Start with flight_for_one. Air.fly runs the flight and Air.look gives the driver one sample
and moves the players. The last check tests how the driver tells the second player when
the first player's flight begins and ends."""
import math
import struct

from driver import geometry, later_rides, watches
from driver.levels import level7
from driver.other_player import NOBODY
from driver.pace import TICKS_PER_SECOND
from tests.common import (AHEAD, AVAILABLE_SEAT, NO_SEAT, ORIGIN, SECOND, WALK_STEP, a_driver, check, facing,
                          load_drive, player_reads, walk_of)
from tests.worlds import MADE_UP, made_up_level, move_on_foot, one_wait

FLIGHT_STEP = 1.2           # distance in the air at full stick in the four ticks between samples
VEHICLE_HANDLE_BASE = 0x50000              # add the parked vehicle's script number
LINE = ((0.0, 0.0, 2.0), (0.0, 30.0, 12.0), (40.0, 60.0, 16.0))         # the way through the air
LANDING = (70.0, 60.0, 1.0)
WAITED_FOR = 900            # global 7 becomes true more than this many ticks after arrival at the end of LINE
# A level in the form that driver/levels/later.py explains. Its wait "air" boards a parked vehicle, flies along LINE
# until global 7 is set, and lands. It starts again if on foot more than 30 ticks into the fly step.
LEVEL = one_wait(air=(("take", (5, 6), ("seated",)),
                      ("fly", LINE, ("dropped",), ("global", 7)),
                      ("land", (LINE[-1], LANDING), ("afoot",))))


class Flyer:
    """Simulates one player who walks in the direction of the stick and flies forward in the direction of the view.
    upon counts samples on foot within 0.7 horizontally of a vehicle. climbed records that count when the player boards."""

    def __init__(self, at):
        self.at, self.yaw, self.pitch, self.stick, self.vehicle = list(at), 0.0, 0.0, (0.0, 0.0), None
        self.until, self.upon, self.climbed, self.landed = None, 0, 0, []

    def ahead(self):
        return facing(self.yaw, self.pitch)

    def take(self, due, words, tick, air):
        """Carry out one line of the script on this player's gamepad. A line that is due later is ignored unless it
        releases the move stick after a delay in ticks. Then until keeps the release tick."""
        if due != "+0":
            if due.endswith("t") and words == ["stick", "left", "0", "0"]:
                self.until = tick + int(due[1:-1])          # (a push's own end)
        elif words[:2] == ["stick", "left"]:
            self.stick, self.until = walk_of(*words[2:]), None
        elif words[:2] == ["stick", "right"]:
            self.yaw -= float(words[2])
            self.pitch = max(-80.0, min(80.0, self.pitch + float(words[3])))
        elif words[:2] == ["press", "x-button"] and self.vehicle is not None:
            self.landed.append(tuple(self.at))
            self.vehicle = None
        elif words[:2] == ["press", "x-button"] and air.offers(self):
            self.vehicle = min(air.free(), key=lambda vehicle: math.dist(vehicle, self.at))
            self.at, self.climbed = list(self.vehicle), self.upon

    def move(self, tick, vehicles):
        if self.until is not None and tick >= self.until:
            self.stick, self.until = (0.0, 0.0), None
        if self.vehicle is not None:
            self.at = [a + FLIGHT_STEP * self.stick[1] * v for a, v in zip(self.at, self.ahead())]
            self.at[2] = max(self.at[2], 0.5)
            self.vehicle[:] = self.at
            return
        move_on_foot(self.at, self.yaw, self.stick, WALK_STEP)
        self.at[2] = 0.0
        self.upon += any(math.dist(self.at[:2], vehicle[:2]) < 0.7 for vehicle in vehicles)


class EvenLook:
    """A rule for the look stick by which a push turns the view as far as it says."""

    @staticmethod
    def push(x, y, least, held=None):
        return (x, y), least

    @staticmethod
    def stick(x, y):
        return x, y

    @staticmethod
    def deflection(axis, angle, seconds, held=0.0):
        return angle


class Air:
    """Simulates the driver's flight through a level with one or two players and two parked vehicles facing along y.
    door is the boarding angle in degrees from the front, or None for any side.
    thrown is the earliest tick at which the first player is thrown out of a vehicle."""

    def __init__(self, two=False, door=None, thrown=None):
        self.two, self.door, self.thrown = two, door, thrown
        # Each vehicle is a position list shared with its pilot while occupied.
        self.vehicles = {5: [3.0, 0.0, 0.5], 6: [3.0, 12.0, 0.5]}
        self.one, self.other, self.tick, self.logs = Flyer((0.0, -3.0, 0.0)), Flyer((-1.0, -3.0, 0.0)), 0, []
        # Arrival tick, greatest distance from LINE through arrival, and positions while waiting there.
        self.came, self.off, self.held = None, 0.0, []
        drive = load_drive()
        self.d = d = drive.Driver(self.send, lambda: "", self.logs.append,
                                  opts=drive.parse_opts(["menus=shared"] if two else []))
        d.look = EvenLook
        d.look_to = lambda *a, **k: False
        d.stick_of_other = lambda side, up: ((-side, up), 2)
        d.running_pace = lambda: TICKS_PER_SECOND
        d.later_go = lambda seconds, tick, reads, pos, fw, key, to: d.push(pos, fw, to["point"], 6, tick, "later")
        d.later_begin(1.0, 100, MADE_UP, tuple(self.one.at))

    def free(self):
        return [vehicle for vehicle in self.vehicles.values()
                if vehicle is not self.one.vehicle and vehicle is not self.other.vehicle]

    def offers(self, player):
        """Whether the game offers a player a seat where it stands."""
        def side(vehicle):
            way = geometry.bearing(vehicle, player.at)
            return abs(geometry.half_turn(way - 90.0 - self.door))
        return player.vehicle is None and any(
            0.7 < math.dist(player.at[:2], vehicle[:2]) < 1.6 and (self.door is None or side(vehicle) < 20.0)
            for vehicle in self.free())

    def send(self, lines):
        for due, *words in (l.split() for l in lines):
            player = self.other if words[:2] == ["pad", "2"] else self.one
            player.take(due, words[2:] if player is self.other else words, self.tick, self)
        return 1

    def seat(self, player):
        """The handle of the vehicle a player sits in, or None."""
        return next((VEHICLE_HANDLE_BASE + n for n, vehicle in self.vehicles.items()
                     if vehicle is player.vehicle), None)

    def reads(self):
        reads = {later_rides.OFFER: AVAILABLE_SEAT if self.offers(self.one) else 0,
                 watches.global_spec(7): int(self.came is not None and self.tick - self.came > WAITED_FOR)}
        for n, vehicle in self.vehicles.items():
            handle, place, ahead = watches.parked_specs(n)
            reads.update({handle: VEHICLE_HANDLE_BASE + n, place: struct.pack("<3f", *vehicle),
                          ahead: struct.pack("<3f", 0.0, 1.0, 0.0)})
        return reads

    def look_of_the_second(self):
        player, s = self.other, self.d.s
        reads = player_reads(player.at, player.ahead(), unit=9)
        reads.update({SECOND.ride: self.seat(player) or NOBODY, SECOND.seat: NO_SEAT if player.vehicle is None else 0,
                      SECOND.ride_place: reads[SECOND.place],
                      SECOND.offer: AVAILABLE_SEAT if self.offers(player) else 0})
        self.d.make_followers()[0].look(self.tick / TICKS_PER_SECOND, self.tick, reads, tuple(self.one.at),
                                   car=s.get("other_car") or s["seat"], turn=self.d.stick_of_other,
                                   flight=self.d.flight(self.tick))

    def look(self):
        """Give the driver one sample, then move both players according to the commands it sends."""
        d, one, goal = self.d, self.one, self.d.goal
        d.s["seat"] = None if one.vehicle is None else {"handle": self.seat(one), "seat": 0, "place": tuple(one.at),
                                                        "forward": (0.0, 1.0, 0.0)}
        d.s["view"] = one.yaw, one.pitch
        if self.two:
            self.look_of_the_second()
        now = self.tick / TICKS_PER_SECOND, self.tick, self.reads(), tuple(one.at), one.ahead()
        if goal != "over" and not d.later_air(*now):
            d.later_walk(*now, goal)
        for player in (one, self.other):
            player.move(self.tick, self.vehicles.values())
        if one.vehicle is not None:
            self.note()

    def note(self):
        """Record the first player's greatest distance from the route and the tick of arrival.
        After arrival, collect the player's positions during the wait at the end of the route."""
        if self.came is None:
            self.off = max(self.off, min(math.dist(self.one.at, self.d.along(LINE, k, self.one.at, 0.0))
                                         for k in (1, 2)))
            if math.dist(self.one.at, LINE[-1]) < 6.0:
                self.came = self.tick
        elif self.tick - self.came < WAITED_FOR:
            self.held.append(tuple(self.one.at))

    def fly(self):
        """Run the flight and return this simulation. With two players, keep sampling after landing to
        catch the second player boarding again."""
        over = 0
        for self.tick in range(104, 12000, 4):
            if self.thrown is not None and self.tick >= self.thrown and self.one.vehicle is not None:
                self.one.vehicle, self.thrown, self.one.at = None, None, [2.0, 8.0, 0.0]
                self.vehicles[6][:] = 3.0, 12.0, 0.5
                continue
            if self.d.goal == "over" and (not self.two or self.other.vehicle is None):
                over += 4
                if over > (1200 if self.two else 0):
                    break
            self.look()
        assert self.d.goal == "over" and self.one.vehicle is None, (self.one.at, self.logs[-8:])
        return self


def flown_well(w):
    """Check the first player's route, wait and landing in w, an Air whose flight is over.
    The player stays close to the route before arrival, stays within 60 units of its end during the wait
    and gets out once, close to the ground at the landing."""
    assert w.off < 8.0 and len(w.held) > 200 and all(math.dist(p, LINE[-1]) < 60.0 for p in w.held), w.off
    assert len(w.one.landed) == 1, w.one.landed
    x, y, z = w.one.landed[0]
    assert math.dist((x, y), LANDING[:2]) < 2.6 and z < 3.3, w.one.landed


@check
def flight_requires_driver_seat():
    """The first player takes an offer only if its kind is 4, 5 or 6, the kinds that offer a seat, and only for seat
    zero."""
    # The low two bytes give the kind, the third byte the seat. The fourth byte is ignored.
    seat_one = (1 << 16) | 4
    seat_zero_high_byte = (0xff << 24) | 5
    for offer in (None, 3, 4, 5, 6, 7, seat_one, seat_zero_high_byte):
        d, sent, _ = a_driver()
        d.parked = lambda reads, objects: [{"place": ORIGIN, "forward": AHEAD}]
        d.later_take(1.0, 100, {later_rides.OFFER: offer}, ORIGIN, AHEAD, "air", (5,))
        assert any("x-button" in line for line in sent) == (offer in (4, 5, 6, seat_zero_high_byte)), (offer, sent)


@check
def flight_reverses_when_stalled():
    """Reverse after 60 slow ticks. Even if stuck in reverse, allow another 60 forward ticks before reversing again."""
    d, sent, _ = a_driver()
    d.s["view"] = (0.0, 0.0)
    d.steer_view = lambda *args: []
    flight = dict(slow=0, back=-1, said=100, line=LINE, i=1)
    for tick, ticks, moved, starts, stick in ((159, 59, 0.0, False, "1.00"), (160, 1, 0.0, True, "-1.00"),
                                             (204, 44, 0.0, False, "-1.00"), (205, 1, 0.0, False, "1.00"),
                                             (264, 59, 0.0, False, "1.00"), (265, 1, 0.0, True, "-1.00")):
        sent.clear()
        assert d.steer(tick, LINE[0], flight, LINE[-1], 1.0, ticks, moved) == starts, (tick, flight)
        assert "+0 stick left 0 " + stick in sent
    assert flight["slow"] == 0 and flight["back"] == 310


@check
def flight_for_one():
    """Into the seat of a parked vehicle once the game offers it, and the flight."""
    with made_up_level(LEVEL):
        flown_well(Air().fly())


@check
def flight_for_two():
    """The first player waits beside the first vehicle until the second sits in it, and takes the next. The second
    flies after it, comes down beside it and gets out."""
    with made_up_level(LEVEL):
        w = Air(two=True).fly()
    flown_well(w)
    assert w.other.landed and w.other.vehicle is None and math.dist(w.other.at[:2], w.one.at[:2]) < 4.0, w.other.at
    for words in ("goes to its own vehicle", "flies after the first"):
        assert any(words in l for l in w.logs), (words, w.logs)
    assert w.d.make_followers()[0].falls == 0


@check
def flight_from_every_side():
    """A seat that is offered from one side only, whichever: round the vehicle to it, never over it."""
    for door in later_rides.OWN_SIDES:
        with made_up_level(LEVEL):
            w = Air(door=door).fly()
        assert not w.one.climbed, (door, w.one.climbed, w.logs[-6:])


@check
def flight_begun_again():
    """Thrown out on the way: into a vehicle again."""
    with made_up_level(LEVEL):
        w = Air(thrown=560).fly()
    assert sum("the seat is offered" in l for l in w.logs) == 2, w.logs
    assert any("out of the vehicle on the way" in l for l in w.logs), w.logs


@check
def flight_told_to_the_second():
    """Checks what the second player is told of the first player's flight. The status is "on" as soon as the scene
    seats the first player and "over" for a while after the flight ends unless the first player boards again."""
    d, _, _ = a_driver()
    seat = {"handle": 1, "seat": 0}
    assert d.flight(5000) is None
    for goal in (4053, "scene7"):           # (the scene can come before volume 53 is counted)
        d.s.update(level=7, goal=level7.GOALS.index(goal), seat=seat)
        assert d.flight(5000) == "on", goal
    d.s.update(goal=level7.GOALS.index("land7"), seat=None, in_flight=6000)
    assert [d.flight(t) for t in (5990, 6000, 8900, 9001)] == [None, "over", "over", None]
    d.s["seat"] = seat
    assert d.flight(6010) == "on"
