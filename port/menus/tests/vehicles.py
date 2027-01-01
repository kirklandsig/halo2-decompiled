"""Test how the runner boards a vehicle and checks when the game replaces it.
Start with MadeUpRoad for driving, replacement and the rules for players who
carry an objective. a_vehicle_is_tried_from_every_side simulates the search
for the driver's seat. The seat and carrier tests also check the game's source."""
import itertools
import math
import re
import struct
import types

from measures.game import ASSAULT, CTF, NEAR_BY, NEAR_RULES, ODDBALL, SLAYER, Carried, Level
from measures.layout import CONTROL, CONTROL_FIRST, CONTROL_SIZE, HEADER_SIZE, OBJECTS, PROBE_MOST, TICKS
from measures.places import MapPlace
from measures.probe import Probe
from measures.profile import angle_between
from measures.variant import FIELDS
from measures.vehicles import (
    OFFER, OFFERS_SEAT, RIDES, SEATS_LISTED, SEAT_SIZE, STEERS, Boarding, board_vehicle, drive_vehicle, offered)
from measures.walking import Walker
from runner.facts import TAGS
from runner.screens import POOL_DATA
from runner.session import PLAYER_SLOTS, SLOT_FLAGS, SLOT_SESSION_USER, SLOT_SIGNED_IN
from runner.source_numbers import source_in_numbers
from tests.common import check, place_read, read_source, replaced
from tests.made_up import PlayedGame, advance_steps, walking_sticks
from tests.things_carried import failed_measurement_names

BOARD_HOLD_TICKS = 15
ATTEMPTS_PER_VEHICLE = 8
BOARD_SEARCH_SECONDS = 500
BOARD_SIMULATION_TICKS = 4200
FIRST_VEHICLE, LOWER_VEHICLE = 0x10001, 0x10002


class MadeUpRoad:
    """Simulate one player and one vehicle. The runner's stick commands move the player or the vehicle.
    VARIANT holds the settings that the runner reads. The other arguments say what the simulated game does, so a
    case can break the rule that the settings ask for. The map gives the vehicle's place a delay of 20 seconds.
    WAIT sets the normal countdown in seconds. A negative value disables replacement. STAYS keeps the old vehicle
    when its replacement arrives. BARS prevents boarding. WALL keeps the player too far from the vehicle to board.
    A positive LEFT selects abandonment instead and gives its expected delay in seconds. GOES_AFTER lets the
    simulation use a different delay."""

    def __init__(self, engine, variant, wait=20, stays=False, bars=False, left=0, goes_after=None, wall=False):
        self.wall = wall        # (between the player and the vehicle)
        self.alone, self.goes_after = 0, left if goes_after is None else goes_after
        self.wait, self.stays, self.bars, self.sits, self.ahead, self.near = wait, stays, bars, False, 0.0, 6.0
        self.me, self.car, self.home, self.count = [8.0, 0.0], [0.0, 0.0], (0.0, 0.0, 0.0), 0
        self.held, self.vehicle_now = None, FIRST_VEHICLE
        self.objects = {self.vehicle_now: self.car}
        self.game = PlayedGame(engine, variant, players=1)
        self.probe = probe = Probe(None, self.game.names.get, lambda mem: None)
        self.mem, self.at, self.rules = self.game, self.game.names.get, 0x200
        self.remove_old_vehicle, self.abandonment_seconds = True, left
        self.respawn_on_destruction, self.index = int(left > 0), 3
        self.game.put(0x200 + NEAR_RULES, "<I", 0xa00)
        self.game.put(0xa00 + NEAR_BY, "<f", self.near)
        probe.mem, probe.pad_line, probe.control = self.game, self.handle_input, lambda pad=None: (1, 0.0, 0.0)

    def within_boarding_distance(self):
        """Return whether the player is close enough for a seat offer or a boarding attempt."""
        return abs(self.me[0] - self.car[0]) < 3

    def offer_seat(self):
        """Offer a seat to a player on foot, marking it unusable when boarding is barred."""
        if self.sits or not self.within_boarding_distance():
            return None
        return FIRST_VEHICLE, not self.bars

    def handle_input(self, text, pad=None):
        """Read the left stick and handle boarding and dismounting on button release."""
        words = text.split()
        if words[0] == "stick" and words[1] == "left":
            self.ahead = float(words[3])
        elif words[0] == "down":
            self.held = self.probe.tick
        elif words[0] == "up" and self.held is not None and self.probe.tick - self.held >= BOARD_HOLD_TICKS:
            self.held = None
            if self.sits:
                self.sits, self.me = False, [self.car[0] + 2, 0.0]
            elif not self.bars and self.within_boarding_distance():
                self.sits = True

    def step(self, tick):
        """One tick of the made-up level."""
        # Walk toward the parked vehicle, drive it away, then walk away from it.
        way = 1 if self.sits or self.me[0] > self.car[0] and abs(self.car[0]) > 5 else -1
        body = self.car if self.sits else self.me
        body[0] += way * self.ahead * (0.3 if self.sits else 0.08)
        if self.sits:
            self.me = list(self.car)
        elif self.wall:
            self.me[0] = max(self.me[0], 6.0)

        # Movement runs every tick. The replacement clock advances once a second.
        if tick % TICKS:
            return
        off = abs(self.car[0]) if self.objects.get(self.vehicle_now) is self.car else 0
        player_near = self.sits or abs(self.me[0] - self.car[0]) < self.near
        if self.respawn_on_destruction:
            self.alone = 0 if player_near or off <= 10 else self.alone + 1
            if self.wait >= 0 and self.alone > self.goes_after:
                self.count, self.alone = 1, 0
        elif self.count == 0 and off > 1:
            self.count = self.wait
        if self.count > 0:
            self.count -= 1
            if self.count == 0 and player_near:
                self.count = 1
            elif self.count == 0:
                if not self.stays:
                    self.objects.pop(self.vehicle_now)
                self.vehicle_now = 0x20002
                self.objects[self.vehicle_now] = [0.0, 0.0]

    # Stand-ins for the methods of measures.game.Level and measures.vehicles.Vehicle.
    def carried(self, unit):
        return Carried(1.0, 0.0, [0, 0], [], (self.me[0], self.me[1], 0.0))

    def position_of(self, index):
        return tuple(self.objects[index]) + (0.0,) if index in self.objects else None

    def places(self, kinds):
        # (the game's first moments have none)
        return [MapPlace(3, 1, 20, [], 5, self.count)] if self.probe.tick > 45 else []

    def is_vehicle(self):
        return True

    def now(self):
        return self.vehicle_now, self.count, 0

    def play(self, steps):
        """Advance the simulation one tick at a time. Resume STEPS when its last wait returns true.
        Return the probe results and the final tick number."""
        wait = lambda: True

        class SeenVehicle:
            """The vehicle as it stood when the step first looked."""
            def __init__(this, level, index):
                this.first, this.home = self.vehicle_now, self.home
                for name in ("remove_old_vehicle", "abandonment_seconds", "respawn_on_destruction",
                             "index", "is_vehicle", "now"):
                    setattr(this, name, getattr(self, name))
        with replaced(Level=lambda probe: self, Vehicle=SeenVehicle, is_there=lambda level, index: index in self.objects,
                      sits_in=lambda level, unit: FIRST_VEHICLE if self.sits else -1,
                      seat_of=lambda level, unit: "driver" if self.sits else None, feet=walking_sticks,
                      carries_something=lambda got, player: True,
                      offered=lambda probe, level: self.offer_seat(),
                      Walker=type("Walker", (Walker,), {"astray": lambda this: None})):
            # Give the step one extra tick per second to finish reporting after its time limit.
            for tick in range(int(PROBE_MOST * (TICKS + 1))):
                self.probe.tick = self.game.tick = tick
                self.probe.now = tick / TICKS
                self.step(tick)
                self.probe.control = lambda pad=None: (
                    1, math.pi if self.me[0] > self.car[0] and abs(self.car[0]) < 5 else 0.0, 0.0)
                wait = advance_steps(steps, wait)
                if wait is None:
                    break
        return self.probe.results, tick


class BoardingTrial:
    """Simulate one approach to a vehicle at the origin, with another vehicle on the floor below.
    DRIVER_SIDE and PASSENGER_SIDE are the directions from the vehicle, in radians, in which each seat is offered.
    None means that the vehicle has no such seat. LOW lets the player walk onto the vehicle.
    On a low vehicle no seat is offered less than 0.9 units from the center."""

    BELOW = (9.0, 9.0, -2.5)

    def __init__(self, low, driver_side, passenger_side):
        self.low, self.driver_side, self.passenger_side = low, driver_side, passenger_side
        self.x, self.y, self.yaw = 9.0, 4.0, 2.0
        self.sticks = {"left": (0, 0), "right": (0, 0)}
        self.held = self.sits = None
        self.tries = self.passenger_boardings = self.tick = 0
        self.nearest_below = 9.0

    def carried(self, unit):
        """Return the player position with empty weapon slots."""
        return Carried(1.0, 0.0, [0, 0], [], (self.x, self.y, 0.0))

    def position_of(self, index):
        """Locate the vehicle on this floor or the one below."""
        return self.BELOW if index == LOWER_VEHICLE else (0.0, 0.0, 0.0)

    def places(self, kinds):
        """List the two vehicle locations on the map."""
        return [MapPlace(index, 1, 20, [], 5, 0) for index in (3, 4)]

    def vehicle_at(self, index):
        """Return the vehicle at this map location, parked at its starting point."""
        first = LOWER_VEHICLE if index == 4 else FIRST_VEHICLE
        return types.SimpleNamespace(first=first, home=self.position_of(first), index=index, is_vehicle=lambda: True)

    def offered_seat(self):
        """Return the seat within reach, giving the passenger seat priority when both are near."""
        far = math.hypot(self.x, self.y)
        if self.sits or far > 2.4 or self.low and far < 0.9:
            return None
        way = math.atan2(self.y, self.x)
        if self.passenger_side is not None and abs(angle_between(way, self.passenger_side)) < 30:
            return "passenger"
        looks = math.atan2(-self.y, -self.x)
        if (self.driver_side is not None and abs(angle_between(way, self.driver_side)) < 30
                and abs(angle_between(looks, self.yaw)) < 30):
            return "driver"
        return None

    def offer(self):
        """Give the runner the vehicle index and whether the offered seat can steer."""
        seat = self.offered_seat()
        return None if seat is None else (FIRST_VEHICLE, seat == "driver")

    def handle_input(self, text, pad=None):
        """Set the sticks or act on a button release, counting passenger boardings separately."""
        words = text.split()
        if words[0] == "stick":
            self.sticks[words[1]] = (float(words[2]), float(words[3]))
        elif words[0] == "down":
            self.held = self.tick
        elif words[0] == "up" and self.held is not None:
            self.tries += 1
            if self.sits:
                self.sits = None
            elif self.tick - self.held >= BOARD_HOLD_TICKS:
                self.sits = self.offered_seat()
                if self.sits == "passenger":
                    self.tries -= 1
                    self.passenger_boardings += 1
            self.held = None

    def move_player(self):
        """Move one tick, keeping the player outside a vehicle too high to walk onto."""
        self.yaw -= self.sticks["right"][0] * 0.12
        pace = self.sticks["left"][1] * 0.075
        x, y = self.x + math.cos(self.yaw) * pace, self.y + math.sin(self.yaw) * pace
        size = math.hypot(x, y)
        self.x, self.y = (x, y) if size >= 1.3 or self.low else (x * 1.3 / size, y * 1.3 / size)
        self.nearest_below = min(self.nearest_below, math.dist(self.BELOW[:2], (self.x, self.y)))

    def run(self, total):
        """Run the boarding search and check that the player ends in the driver's seat exactly when there is one.
        TOTAL limits the search attempts, or is None. The trial counts button releases except passenger boardings.
        The search must end within BOARD_SIMULATION_TICKS with at most ATTEMPTS_PER_VEHICLE such releases.
        It must stay away from the vehicle downstairs. Without a TOTAL it must never board as a passenger."""
        probe = Probe(None, lambda name: None, lambda mem: None)
        probe.pad_line, probe.control = self.handle_input, lambda pad=None: (1, self.yaw, 0.0)
        probe.tick, probe.now, wait, drives = 0, 0.0, lambda: True, None
        with replaced(Vehicle=BoardingTrial.vehicle_at, is_there=lambda level, index: True,
                      sits_in=lambda level, unit: FIRST_VEHICLE if self.sits else -1,
                      carries_something=lambda got, player: False, seat_of=lambda level, unit: self.sits,
                      feet=walking_sticks, offered=lambda probe, level: level.offer()):
            way = Boarding(probe, self, Walker(probe, 0), lambda: 1, ATTEMPTS_PER_VEHICLE, total)
            steps = way.run(BOARD_SEARCH_SECONDS)
            for tick in range(BOARD_SIMULATION_TICKS):
                probe.tick = self.tick = tick
                probe.now = tick / TICKS
                self.move_player()
                wait = advance_steps(steps, wait)
                if wait is None:
                    drives = way.drives()
                    break
        assert (drives == (self.driver_side is not None) and self.tries <= ATTEMPTS_PER_VEHICLE
                and self.nearest_below > 4 and (total or not self.passenger_boardings)), (
                    self.low, total, self.driver_side, tick, vars(self), drives)


@check
def a_vehicle_is_tried_from_every_side():
    """Approach the driver's seat from different sides while facing the vehicle. Try both a vehicle that blocks
    the player and one low enough to walk onto. Check the eight-try limit when no driver can board.
    Without a total try limit the player must avoid the passenger seat. Ignore the nearer vehicle downstairs."""
    # Releasing one tick too soon counts a try. Taking the passenger seat counts only a boarding.
    trial = BoardingTrial(low=False, driver_side=None, passenger_side=0.0)
    trial.x, trial.y = 1.5, 0.0
    trial.handle_input("down")
    trial.tick = BOARD_HOLD_TICKS - 1
    trial.handle_input("up")
    assert (trial.sits, trial.tries, trial.passenger_boardings) == (None, 1, 0), vars(trial)
    trial.handle_input("down")
    trial.tick += BOARD_HOLD_TICKS
    trial.handle_input("up")
    assert (trial.sits, trial.tries, trial.passenger_boardings) == ("passenger", 1, 1), vars(trial)

    # The last two cases offer a passenger seat on the way to the driver or as the only seat.
    ways = ([(math.radians(a), None) for a in range(0, 360, 40)] +
            [(None, None), (math.radians(120), math.radians(24)), (None, math.radians(24))])
    for low, total, (driver_side, passenger_side) in itertools.product((False, True), (ATTEMPTS_PER_VEHICLE, None), ways):
        if driver_side is None and total is None:
            continue  # With no driver seat and no total limit the search runs until time expires.
        BoardingTrial(low, driver_side, passenger_side).run(total)


@check
def the_seat_a_player_is_offered_is_read():
    """Check that offered() distinguishes a driver's seat from a seat that cannot steer.
    It must return None for a different interaction or a vehicle index of -1.
    Check the interaction record, seat list and can_steer bit against the game's source."""
    game = PlayedGame(SLAYER, {})
    game.names.update({CONTROL: 0x110, OBJECTS: 0x114, TAGS: 0x118, PLAYER_SLOTS: 0x200})
    # The first controller uses session user 1. User 0 has a fixed offer for seat 0.
    game.put(0x200 + SLOT_FLAGS, "<I", SLOT_SIGNED_IN)
    game.put(0x200 + SLOT_SESSION_USER, "<i", 1)
    # Object 0x21 points to a vehicle with tag 5. Its two seats differ in the can_steer flag.
    for at, value in ((0x110, 0x6000), (0x114, 0x120), (0x120 + POOL_DATA, 0x7400),
                      (0x7400 + 0x21 * HEADER_SIZE + 8, 0x7a00), (0x7a00, 0xe0010005), (0x118, 0x7b00),
                      (0x7b00 + 5 * 16 + 8, 0x7c00), (0x7c00 + SEATS_LISTED, 0x7f00 - SEAT_SIZE),
                      (0x7f00 - SEAT_SIZE, 0x8), (0x7f00, 0x804)):
        game.put(at, "<I", value)
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem = game
    record, index = 0x6000 + CONTROL_FIRST + CONTROL_SIZE + OFFER, struct.unpack("<i", b"\x21\x00\x07\xe0")[0]
    game.put(record - CONTROL_SIZE, "<hhi", 5, 0, index)
    for kind, seat, thing, want in ((5, 1, index, (index, True)), (5, 0, index, (index, False)),
                                    (6, 1, index, (index, True)), (8, 0, index, None), (0, 0, -1, None),
                                    (5, 1, -1, None)):
        game.put(record, "<hhi", kind, seat, thing)
        assert offered(probe, Level(probe)) == want, (kind, seat, thing, offered(probe, Level(probe)))

    game.put(record, "<hhi", 5, 1, index)
    game.put(0x200 + SLOT_FLAGS, "<I", 0)
    assert offered(probe, Level(probe)) is None

    builder, interaction = "player_control_action_builder.cpp", "player_interaction.cpp"
    offer = re.search(r"player_find_interaction_target\(\w+, &?(\w+->\w+)\);", source_in_numbers(builder)).group(1)
    assert place_read(builder, offer, "s_player_control_action_state") == OFFER, offer
    code = source_in_numbers(interaction)
    assert re.findall(r"case ([123]):\s*candidate\.priority = (\d);", code) == [
        (str(rank), str(kind)) for rank, kind in enumerate(OFFERS_SEAT, 1)]
    # Match the <hhi layout in offered() to the game's priority, seat index and object index.
    seat = re.search(r"(?:\*\(short \*\)&)?(candidate\.\w+) = \(short\)seat_index;", code).group(1)
    assert [place_read(interaction, words, "s_target_candidate")
            for words in ("candidate.priority", seat, "candidate.object_index")] == [0, 2, 4], seat
    code = read_source("units.h")
    assert (re.search(r"struct s_seat_definition_flags\s*\{\s*dword hides_rider : 1;"
                      r"\s*dword \w+ : 1;\s*dword can_steer : 1;", code)
            and STEERS == 1 << 2)
    assert "CHECK_SIZE(s_unit_seat_definition, 0x%x);" % SEAT_SIZE in code
    assert ("CHECK_OFFSET(s_unit_definition, unit.seats.address, 0x%x);" % SEATS_LISTED
            in read_source("object_tag_definitions.h"))
    assert ("#define UNIT_SEATS(definition) (*(s_unit_seat_definition **)((definition) + "
            "offsetof(s_unit_definition, unit.seats.address)))" in read_source("unit_object_type.cpp"))


def check_drive(road, wrong, *case):
    """Run the driving step and report the case, elapsed ticks and results on a mismatch."""
    results, ticks = road.play(drive_vehicle(road.probe, 14))
    assert results and failed_measurement_names(results) == wrong, (*case, ticks, results)


@check
def the_vehicle_steps_judge_a_made_up_level():
    """Check that {game drives N} detects late, forbidden or missing replacements and an old vehicle
    that stays behind. Check that {game boards N} enforces each game type's rule for objective carriers."""
    road = MadeUpRoad(SLAYER, {})
    for distance in (-3, 3):
        road.me[0] = distance
        assert road.offer_seat() is None
        road.me[0] = math.copysign(2.99, distance)
        assert road.offer_seat() == (FIRST_VEHICLE, True)

    # Neither a missing vehicle nor its replacement at the same position starts the original's timer.
    road = MadeUpRoad(SLAYER, {})
    road.car[0] = 8.0
    road.objects.clear()
    road.step(0)
    assert road.count == 0, road.count
    road.objects[road.vehicle_now] = list(road.car)
    road.step(int(TICKS))
    assert road.count == 0, road.count

    # VALUE is setting 0x4b, the respawn of vehicles: 0 the map's own 20 seconds, 1 never, 2 half the time, 3 twice
    # the time (respawn_seconds in measures/places.py). WRONG lists the measurements that must fail.
    for value, wait, stays, wrong in ((0, 20, False, []), (2, 10, False, []), (3, 40, False, []), (1, -1, False, []),
                                      (0, 40, False, ["the wait", "the next vehicle"]),
                                      (1, 20, False, ["the wait", "the next vehicle"]),
                                      (0, -1, False, ["the wait", "the next vehicle"]), (0, 20, True, ["the place"])):
        road = MadeUpRoad(SLAYER, {0x4b: value}, wait, stays)
        check_drive(road, wrong, value, wait, stays)
    # (the last: a vehicle that comes where none may, long after the time the map gives the place)
    for value, wait, left, goes_after, wrong in (
            (0, 20, 25, 25, []), (3, 40, 25, 25, []), (1, -1, 25, 25, []), (0, 20, 25, 50, ["the next vehicle"]),
            (1, 20, 25, 25, ["the next vehicle"]), (1, 20, 90, 90, ["the next vehicle"])):
        road = MadeUpRoad(SLAYER, {0x4b: value}, wait, left=left, goes_after=goes_after)
        check_drive(road, wrong, value, wait, left, goes_after)
    for engine, setting in RIDES.items():
        for on, bars, right in ((1, False, True), (0, True, True), (1, True, False), (0, False, False)):
            road = MadeUpRoad(engine, {setting: on}, bars=bars)
            results, ticks = road.play(board_vehicle(road.probe, 4))
            expected = [] if right else ["the driver's seat"]
            assert results and failed_measurement_names(results) == expected, (engine, on, bars, results)
    # (a carrier that never comes to a vehicle has not been kept out of one)
    road = MadeUpRoad(ODDBALL, {RIDES[ODDBALL]: 0}, bars=True, wall=True)
    results, ticks = road.play(board_vehicle(road.probe, 4))
    assert (failed_measurement_names(results) == ["the driver's seat"]
            and "0 tries" in str(results)), (ticks, results)
    code = read_source("game_engine_shared_rules.cpp")
    code = code[code.index("static inline bool game_engine_carrier_barred_from_vehicles()"):][:500]
    order = [code.index(words) for words in (
            "mode == _match_engine_capture_the_flag || mode == _match_engine_assault",
            "!g_current_game->flag_and_bomb_rules.carrier_can_use_vehicles", "mode == _match_engine_oddball",
            "!g_current_game->oddball_rules.carrier_can_use_vehicles")]
    assert order == sorted(order), order
    # The bit of carrier_can_use_vehicles in flag_and_bomb_rules (twice) and in oddball_rules (include/main/globals.h).
    assert [FIELDS[RIDES[e]][2] for e in (CTF, ASSAULT, ODDBALL)] == [4, 4, 0]
