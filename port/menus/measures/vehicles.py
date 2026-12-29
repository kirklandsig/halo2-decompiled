"""Test whether an objective carrier can drive a vehicle and when a vehicle driven away gets replaced.
Start with board_vehicle for the carrier test or drive_vehicle for the replacement test.
Both use Boarding to find a vehicle and try to get into the driver's seat."""
import math
import struct

from measures.game import (
    ASSAULT, CTF, NEAR_BY, NEAR_RULES, ODDBALL, Level, carries_something, player_at, read_game,
    read_game_and_player, settings_of, unit_of)
from measures.layout import ENGINE, PROBE_MOST, SCENARIO, TICKS
from measures.level_things import VEHICLE, header_offset
from measures.places import CHOICES, PLACES, PLACE_SIZE, STATES_AT, STATE_SIZE, respawn_seconds
from measures.profile import INTERACT, angle_between
from measures.walking import Walker, button_for
from runner.memory import read_block, read_word

OBJECT_KIND_AT = 3  # Byte offset of the kind in level_things.OBJECT_HEADER.
OBJECT_CARRIER, PLACE_LEFT, PLACE_AT = 0x14, 0x10, 0x40    # what carries an object; a place's rules and its middle
# a vehicle's: the unit that drives it, and the one that fires its weapon
SEATS = (0x248, "driver"), (0x24c, "gunner")
# by game type, the setting that lets the carrier of a flag, bomb or ball drive (game_engine_carrier_barred_from_vehicles)
RIDES = {CTF: 0x39, ASSAULT: 0x42, ODDBALL: 0x2e}


class Vehicle:
    """Track a vehicle and its spawn point. The game records the respawn countdown and the time
    the vehicle has spent abandoned, both in seconds. A zero countdown means no timer is running.
    self.first is the index of the object that stood there when this record was made. now() gives the current one."""

    def __init__(self, level, index):
        self.index, self.mem, engine = index, level.mem, read_word(level.mem, level.at(ENGINE))
        scenario = read_word(level.mem, level.at(SCENARIO))
        self.entry = engine + STATES_AT + index * STATE_SIZE
        raw = read_block(level.mem, read_word(level.mem, scenario + PLACES + 4) + index * PLACE_SIZE, PLACE_SIZE)
        self.remove_old_vehicle = bool(raw[0] & 2)
        # The respawn timer starts on movement (0) or destruction (1).
        self.abandonment_seconds, self.respawn_on_destruction = struct.unpack_from("<2h", raw, PLACE_LEFT)
        self.home = struct.unpack_from("<3f", raw, PLACE_AT)
        self.objects, self.first = level.objects, self.now()[0]

    def is_vehicle(self):
        """Whether it is a vehicle, by its kind of object."""
        raw = (read_block(self.mem, self.objects + header_offset(self.first) + OBJECT_KIND_AT, 1) if self.first != -1
               else None)
        return raw is not None and raw[0] == VEHICLE

    def now(self):
        """Return the current object index, seconds until replacement and seconds spent abandoned.
        If the read fails, return (-1, 0, 0)."""
        return struct.unpack("<i2h", read_block(self.mem, self.entry, STATE_SIZE) or b"\xff\xff\xff\xff" + bytes(4))


def is_there(level, index):
    """Whether an object's index still names it, and not another in its place in the pool."""
    raw = read_block(level.mem, level.objects + header_offset(index), 2) if index != -1 else None
    return raw is not None and struct.unpack("<H", raw)[0] == index >> 16 & 0xffff


def sits_in(level, unit):
    """The vehicle a player's unit sits in, or -1 (the object that carries it)."""
    raw = read_block(level.mem, level.object(unit), OBJECT_CARRIER + 4) if unit != -1 else None
    return struct.unpack_from("<i", raw, OBJECT_CARRIER)[0] if raw else -1


def seat_of(level, unit):
    """The seat a player's unit has in what it sits in: "driver", "gunner", "passenger", or None outside."""
    index = sits_in(level, unit)
    if index == -1:
        return None
    return next((name for at, name in SEATS if read_word(level.mem, level.object(index) + at) == unit & 0xffffffff),
                "passenger")


# what the game offers a player, found anew each frame (player_find_interaction_target) and kept beside its gamepad's
# angles (player_control_build_action): the kind, 4 to 6 for a seat, its number and its object; and a unit's list of
# seats in its tag, with the flag of those that steer (s_unit_seat_definition)
OFFER, OFFERS_SEAT, SEATS_LISTED, SEAT_SIZE, STEERS = 0x6c, (4, 5, 6), 0x1cc, 0xb0, 4


def offered(probe, level):
    """The seat the game offers the step's player: (its object, whether it steers), or None where it offers none."""
    raw = probe.control_record()
    if raw is None:
        return None
    kind, seat, index = struct.unpack_from("<hhi", raw, OFFER)
    if kind not in OFFERS_SEAT or index == -1:
        return None
    tag = read_word(probe.mem, level.object(index))
    data = None if tag is None else probe.tag(tag)
    seats = read_word(probe.mem, data and data + SEATS_LISTED)
    return index, bool((read_word(probe.mem, seats and seats + seat * SEAT_SIZE) or 0) & STEERS)


def comes_back(wait, begun, moved_off, free, left):
    """Return the earliest expected replacement tick, or None if neither timer applies.
    WAIT is the respawn delay in seconds from tick BEGUN. A negative WAIT disables replacement.
    FREE is the last tick the test player was in or near the vehicle. If it moved more than ten units
    (MOVED_OFF), abandonment can trigger replacement once the time since FREE exceeds LEFT seconds.
    A zero LEFT disables the abandonment timer."""
    if wait < 0:
        return None
    ways = [] if begun is None else [max(begun + wait * TICKS, free)]
    return min(ways + ([free + (left + 1) * TICKS] if left and moved_off else []), default=None)


NO_NEARER = 25.0          # seconds
# Add FLOORS_APART per unit of height difference when choosing a vehicle.
# A blocked approach counts as reaching it only within LEVEL_WITH vertically.
FLOORS_APART, LEVEL_WITH = 10.0, 1.8
BLOCKED_HORIZONTAL_LIMIT = 3.2
BLOCKED_TICK_LIMIT = 12
SIDES = tuple(math.radians(angle) for angle in range(0, 360, 45))


class Boarding:
    """Try to put the player identified by UNIT() in the driver's seat of a vehicle at its spawn point.
    Prefer nearby vehicles at the player's height. Approach directly first, then change sides in 45-degree
    steps because the seat offered depends on the approach and facing (vehicle_seat_accepts_approach).

    Normally press the button only for the driver's seat. With a TOTAL attempt limit, also press when blocked
    beside the vehicle and leave any other seat. Switch vehicles after TRIES_MOST attempts or NO_NEARER
    seconds without progress."""

    def __init__(self, probe, level, walker, unit, tries_most=8, total=None):
        self.probe, self.level, self.walker, self.unit = probe, level, walker, unit
        self.tries_most, self.total = tries_most, total
        self.take = button_for(probe, INTERACT)
        self.vehicle, self.refused = None, set()    # the one it goes for, and the places of those it has left
        self.seats, self.tries = [], 0              # the seats it had on the way, and how often it stood at a vehicle
        self.nearest = math.inf                     # how near it came to any
        self.waits_since = probe.now
        # at this vehicle: the tries, the side it comes from now, the first one
        self.tried, self.side, self.first = 0, None, 0.0
        self.steps_off = False                      # whether it goes to where its way up to the vehicle begins
        # Track progress on this approach in game ticks and across approaches to this vehicle in real seconds.
        # closest is (distance, tick) for this approach, near is (distance, real time) for this vehicle.
        self.begun, self.closest = 0, (math.inf, 0)
        self.near = math.inf, probe.now

    def drives(self):
        """Whether it sits in the vehicle, to drive."""
        one, unit = self.vehicle, self.unit()
        return one is not None and sits_in(self.level, unit) == one.first and seat_of(self.level, unit) == "driver"

    def run(self, longest, look=None):
        """The way into a vehicle, with LONGEST seconds to start approaches: a generator of waits. LOOK(vehicle) is
        called before each step towards it."""
        probe, walker, late = self.probe, self.walker, self.probe.now + longest
        walker.patient = True
        while probe.now < late and not self.drives() and not (self.total and self.tries >= self.total):
            mine = self.level.carried(self.unit())
            if mine and self.vehicle is None and not self.choose(mine.position):
                if not self.refused and probe.now - self.waits_since > 15:
                    break
                # (a game's first moments have none yet; and once each was tried, they are tried again)
                self.refused.clear()
                yield probe.ticks(10)
                continue
            there = (self.level.position_of(self.vehicle.first)
                     if self.vehicle and is_there(self.level, self.vehicle.first) else None)
            if not mine or there is None:
                self.vehicle = self.vehicle if there else None
                yield probe.ticks(10)
                continue
            if look:
                look(self.vehicle)
            yield from self.come_nearer(mine.position, there)
            yield probe.ticks(3)
        walker.stop()
        walker.patient = False

    def choose(self, mine):
        """Choose a vehicle near MINE that is still at its spawn point and is not on the refused list.
        Favor vehicles at the player's height. Reset the approach and return True if a vehicle is found.
        Otherwise set self.vehicle to None and return False."""
        places = [Vehicle(self.level, p.index) for p in self.level.places(CHOICES)
                  if p.stands is not None and p.index not in self.refused]
        places = [v for v in places if v.is_vehicle() and math.dist(self.level.position_of(v.first), v.home) < 1]
        self.vehicle = min(places, key=lambda v: math.dist(v.home, mine) + FLOORS_APART * abs(v.home[2] - mine[2]),
                           default=None)
        if self.vehicle:
            self.tried, self.side, self.waits_since, self.near = 0, None, self.probe.now, (math.inf, self.probe.now)
        return self.vehicle is not None

    def leave(self):
        """This vehicle is left for another."""
        self.refused.add(self.vehicle.index)
        self.vehicle = self.side = None

    def come_nearer(self, mine, there):
        """Guide the player from MINE toward the vehicle at THERE for one step.
        Try the driver's seat when the game offers it. A blocked approach also counts as an attempt,
        but the player presses the button then only with a TOTAL attempt limit.
        Give up on the vehicle if the player makes no progress for NO_NEARER seconds."""
        probe, walker = self.probe, self.walker
        far, bearing = math.dist(there[:2], mine[:2]), math.atan2(mine[1] - there[1], mine[0] - there[0])
        self.nearest = min(self.nearest, math.dist(there, mine))
        if self.side is None:
            self.first = self.first if self.tried else bearing
            self.side = self.first + SIDES[self.tried % len(SIDES)]
            self.steps_off, self.begun, self.closest = self.tried > 0, probe.tick, (far, probe.tick)
            walker.best, walker.since = math.inf, probe.tick        # (another way from here)
        if self.steps_off and self.step_off(mine, there, far, bearing):
            self.closest = far, probe.tick
        else:
            self.steps_off, askew = False, walker.step(mine, there, 0.6)
            # (nearer still, or it has yet to turn to it)
            if far < self.closest[0] - 0.05 or askew is None or abs(askew) > 15:
                self.closest = far, probe.tick
            steers = offered(probe, self.level) == (self.vehicle.first, True)
            stopped = (far < BLOCKED_HORIZONTAL_LIMIT and abs(there[2] - mine[2]) < LEVEL_WITH
                       and probe.tick - self.closest[1] > BLOCKED_TICK_LIMIT)
            if steers or stopped:           # (up to it, and it stands in the way)
                yield from self.try_seat(steers)
            elif probe.now - self.near[1] > NO_NEARER:
                self.leave()
        if far < self.near[0] - 0.5:
            self.near = far, probe.now

    def step_off(self, mine, there, far, bearing):
        """A step to where the way up to the vehicle begins, on the side it comes from now: round the vehicle, not
        through it. False once the player is there, or has taken too long."""
        begin = there[0] + 3.0 * math.cos(self.side), there[1] + 3.0 * math.sin(self.side), mine[2]
        if math.dist(begin, mine) <= 0.7 or self.probe.tick - self.begun >= 8 * TICKS:
            return False
        turn = angle_between(bearing, self.side)
        if abs(turn) > 50 and far < 5:
            part = bearing + math.radians(math.copysign(40, turn))
            begin = there[0] + 3.4 * math.cos(part), there[1] + 3.4 * math.sin(part), mine[2]
        self.walker.since = self.probe.tick           # (its aim moves with it: no reason to stray)
        self.walker.step(mine, begin, 0.3)
        return True

    def hold_button(self, after):
        """Holds the button that gets it in or out, and waits AFTER ticks."""
        self.probe.pad_line("down %s" % self.take)
        yield self.probe.ticks(24)
        self.probe.pad_line("up %s" % self.take)
        yield self.probe.ticks(after)

    def try_seat(self, steers):
        """One try at the vehicle; STEERS: the game offers the driver's seat."""
        self.walker.stop()
        if steers or self.total:
            yield from self.hold_button(20)
        self.tried, self.tries, self.side, seat = self.tried + 1, self.tries + 1, None, seat_of(self.level, self.unit())
        if seat:
            self.seats.append(seat)
        if self.drives():
            return
        for _ in range(4):                          # (another seat: out of it again)
            if seat_of(self.level, self.unit()) is None:
                break
            yield from self.hold_button(40)
        self.near = self.near[0], self.probe.now
        if self.tried >= self.tries_most:
            self.leave()


# Real seconds reserved within PROBE_MOST for each measurement.
CARRIER_CHECK_SECONDS = 20
DRIVE_AND_WAIT_SECONDS = 100
FINAL_CHECK_SECONDS = 10
# Allow for movement and countdown changes between observations.
DRIVING_SHORTFALL_UNITS = 1
COUNTDOWN_SHORTFALL_SECONDS = 2
REPLACEMENT_ERROR_SECONDS = 3
SPAWN_TOLERANCE_UNITS = 1.5

TRIED_LEAST = 3         # how many tries a carrier needs for its staying out to count, or all it was given if fewer


def board_vehicle(probe, times):
    """Give a flag, bomb or ball carrier up to TIMES attempts to drive while keeping the objective.
    With the game's RIDES setting off, the weapon's driver and gunner seat restrictions apply
    (game_engine_carrier_barred_from_vehicles). The test allows a passenger seat but expects the carrier
    to stay out of the driver's and gunner's seats."""
    got, me = read_game_and_player(probe)
    began = probe.tick
    values, engine = settings_of(got)
    lets, had = bool(values.get(RIDES.get(engine))), carries_something(got, me)
    way = Boarding(probe, Level(probe), Walker(probe, probe.pad), lambda: unit_of(probe, me), times, times)
    yield from way.run(PROBE_MOST - CARRIER_CHECK_SECONDS)
    after, sits = read_game(probe.mem, probe.at), way.drives()
    kept, seats = bool(after) and carries_something(after, me), set(way.seats)
    where = "no vehicle" if way.vehicle is None and not way.tries else "in it" if sits else "not in it"
    probe.said([("the carrier", "has it as it comes to the vehicle", "so" if had else "no", had),
                ("the driver's seat", "setting 0x%x %s: %s" % (RIDES.get(engine, 0), "on" if lets else "off",
                                                               "it gets in" if lets else "it stays out"),
                 "%s after %.0f s and %d tries%s, and %s it" %
                 (where, (probe.tick - began) / TICKS, way.tries, ", as " + ", ".join(sorted(seats)) if seats else "",
                  "still has" if kept else "has lost"), kept and (sits if lets else not sits and way.tries >= min(
                      times, TRIED_LEAST) and not {"driver", "gunner"} & seats))])


class DrivenAway:
    """A vehicle that a player drives away from its place and leaves: when the next one comes there
    (game_engine_update_map_items), and what becomes of the old one."""

    def __init__(self, probe, me):
        self.probe, self.me, self.level, self.walker = probe, me, Level(probe), Walker(probe, probe.pad)
        self.near_by, = struct.unpack("<f", read_block(
            probe.mem, read_word(probe.mem, self.level.rules + NEAR_RULES) + NEAR_BY, 4))
        self.vehicle, self.far = None, 0.0
        # Record the tick and seconds left at the first positive countdown for the original vehicle,
        # and the first change of object index (tick, index).
        # An empty place (-1) counts as a change even before another vehicle appears.
        self.wait_began = self.wait_asked = self.first_change = None
        self.free_since = probe.tick                            # since when nobody is near the old one

    def unit(self):
        return unit_of(self.probe, self.me)

    def observe_vehicle(self, vehicle=None):
        """Track the spawn point and return the original vehicle's current position, or None once it is gone."""
        one, level, tick = vehicle or self.vehicle, self.level, self.probe.tick
        current_index, wait, _ = one.now()
        original_position = level.position_of(one.first) if is_there(level, one.first) else None
        mine = level.carried(self.unit())
        if current_index != one.first:
            self.first_change = self.first_change or (tick, current_index)
        elif wait > 0 and self.wait_began is None:
            self.wait_began, self.wait_asked = tick, wait
        if original_position:
            self.far = max(self.far, math.dist(original_position, one.home))
            if (sits_in(level, self.unit()) == one.first or
                    mine and math.dist(original_position, mine.position) < self.near_by):
                self.free_since = tick
        return original_position

    def drive_off(self, units):
        """Drive UNITS from the spawn point. If progress stalls, alternate reversing with a turn and driving forward."""
        probe, axes = self.probe, self.walker.axes
        late, last, back = probe.tick + 40 * TICKS, [], False
        while probe.tick < late:
            at = self.observe_vehicle()
            if at is None or math.dist(at, self.vehicle.home) >= units:
                break
            last = (last + [at])[-8:]
            if len(last) == 8 and math.dist(last[0], at) < 0.4:
                back, last = not back, []
                probe.pad_line("stick %s %.2f 0" % (axes["turn"][0], 0.8 if back else 0.0))
            probe.pad_line("stick %s 0 %d" % (axes["ahead"][0], -1 if back else 1))
            yield probe.ticks(5)
        self.walker.stop()

    def leave(self, boarding):
        """Waits a little for the vehicle to stop, tries to get out and walks away from it."""
        probe, level = self.probe, self.level
        for _ in range(6):
            yield probe.ticks(20)
            self.observe_vehicle()
            yield from boarding.hold_button(20)
            if sits_in(level, self.unit()) == -1:
                break
        late = probe.tick + 45 * TICKS
        while probe.tick < late and self.first_change is None:
            at, mine = self.observe_vehicle(), level.carried(self.unit())
            if at is None or mine and math.dist(at, mine.position) > self.near_by + 3:
                break
            if mine:
                position = mine.position
                way = [m - a for m, a in zip(position[:2], at[:2])]
                size = math.hypot(*way) or 1.0
                goal = tuple(m + 8 * w / size for m, w in zip(position[:2], way)) + (position[2],)
                self.walker.step(position, goal, 0.5)
            yield probe.ticks(4)
        self.walker.stop()

    def due(self, wait):
        """The tick at which the next one should come, with a WAIT of so many seconds, or None."""
        one = self.vehicle
        begun = None if one.respawn_on_destruction else self.wait_began
        return comes_back(wait, begun, self.far > 10, self.free_since, one.abandonment_seconds)

    def await_next(self, wait, seconds, late):
        """Watch for the first change of object at the spawn point, even if the point becomes empty.
        Stop at the real-time deadline LATE or 20 game seconds past the expected tick, whichever comes first.
        If due(WAIT) gives no expected tick, allow 12 game seconds past the longer of the map's delay SECONDS
        and the abandonment delay, still subject to LATE."""
        while self.first_change is None and self.probe.now < late:
            due = self.due(wait)
            if due is None:
                delay = max(seconds, self.vehicle.abandonment_seconds) + 12
                deadline = self.free_since + delay * TICKS
            else:
                deadline = due + 20 * TICKS
            if self.probe.tick >= deadline:
                break
            self.observe_vehicle()
            yield self.probe.ticks(5)

    def since(self, tick):
        """Return TICK in words for a verdict: the seconds since the wait began, if it did, and the seconds since
        somebody was last near the old vehicle."""
        return "%safter %.1f s with nobody near" % (
            "" if self.wait_began is None else "%.1f s after the wait began, " % ((tick - self.wait_began) / TICKS),
            (tick - self.free_since) / TICKS)

    def verdicts(self, units, value, seconds, wait):
        """Return verdicts on the distance driven, the respawn countdown and the replacement time.
        SECONDS is the map's delay. Setting 0x4b at VALUE changes it to WAIT seconds.
        Skip the countdown check when destruction starts the timer."""
        one, wanted, first_change, asked = self.vehicle, self.due(wait), self.first_change, self.wait_asked
        out = [("the old vehicle", "driven %d units away" % units, "%.1f units from its place" % self.far,
                self.far >= units - DRIVING_SHORTFALL_UNITS)]
        if not one.respawn_on_destruction:
            out.append(("the wait", "setting 0x4b at %d, a place of %d s: %s" %
                                    (value, seconds, "none" if wait < 0 else "%d s" % wait),
                        "none" if asked in (None, -1) else "%d s" % asked,
                        asked in (None, -1) if wait < 0 else
                        asked is not None and wait - COUNTDOWN_SHORTFALL_SECONDS <= asked <= wait))
        # (a wait that never began, and should have, has no tick to hold the next one to)
        asks = (self.since(wanted) if wanted is not None else "never" if wait < 0 or one.respawn_on_destruction
                else "%d s after the wait begins" % wait)
        if first_change is None:
            seen = "none in %.0f s" % ((self.probe.tick - self.free_since) / TICKS)
            right = wanted is None and asks == "never"
        else:
            tick, _ = first_change
            seen = self.since(tick)
            right = wanted is not None and abs(tick - wanted) <= REPLACEMENT_ERROR_SECONDS * TICKS
        out.append(("the next vehicle", asks, seen, right))
        return out

    def place_verdict(self):
        """Where the next one stands, and whether the old one is still there."""
        one = self.vehicle
        new, kept = Level(self.probe).position_of(self.first_change[1]), is_there(self.level, one.first)
        expected = "gone" if one.remove_old_vehicle else "where it was left"
        distance = math.dist(new, one.home) if new is not None else None
        seen = "%.1f units from it" % distance if new else "nothing there"
        return [("the place", "the next one stands there, the old one is %s" % expected,
                 "%s, the old one is %s" % (seen, "there" if kept else "gone"),
                 distance is not None and distance < SPAWN_TOLERANCE_UNITS and kept != one.remove_old_vehicle)]


def drive_vehicle(probe, units):
    """Check when a new vehicle comes to a place whose own was driven UNITS away, and what becomes of the old one.
    The player at the step's gamepad goes to a nearby vehicle at its place, favoring its own height, gets in, drives it
    away, gets out and leaves it."""
    began, late = probe.tick, probe.now + PROBE_MOST - FINAL_CHECK_SECONDS
    away = DrivenAway(probe, player_at(probe))
    way = Boarding(probe, away.level, away.walker, away.unit)
    yield from way.run(PROBE_MOST - DRIVE_AND_WAIT_SECONDS, away.observe_vehicle)
    sits, away.vehicle = way.drives(), way.vehicle
    took = (probe.tick - began) / TICKS
    out = [("the vehicle", "the player gets into it, to drive",
            "after %.0f s, at place %d" % (took, way.vehicle.index) if sits
            else "it did not drive one in %.0f s, %.1f from one at the nearest%s" % (
                took, way.nearest, "".join(", as " + seat for seat in sorted(set(way.seats)))),
            sits)]
    if sits:
        yield from away.drive_off(units)
        yield from away.leave(way)
        value = settings_of(read_game(probe.mem, probe.at))[0][0x4b]
        seconds = next(p.seconds for p in away.level.places(CHOICES) if p.index == way.vehicle.index)
        wait = respawn_seconds(seconds, value)
        yield from away.await_next(wait, seconds, late)
        out += away.verdicts(units, value, seconds, wait)
        if away.first_change:
            yield probe.ticks(10)
            out += away.place_verdict()
    probe.said(out)
