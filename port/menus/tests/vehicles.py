"""Test how the runner boards a vehicle and checks when the game replaces it.
Start with MadeUpRoad for driving, replacement and the rules for players who
carry an objective. a_vehicle_is_tried_from_every_side simulates the search
for the driver's seat. The seat and carrier tests also check the game's source."""
import itertools
import math
import os
import re
import struct
import types

from measures.game import ASSAULT, CTF, NEAR_BY, NEAR_RULES, ODDBALL, Level
from measures.layout import CONTROL, CONTROL_FIRST, CONTROL_SIZE, HEADER_SIZE, OBJECTS, PROBE_MOST
from measures.places import MapPlace
from measures.probe import Probe
from measures.profile import angle_between
from measures.variant import FIELDS
from measures.vehicles import (
    OFFER, OFFERS_SEAT, RIDES, SEATS_LISTED, SEAT_SIZE, STEERS, Boarding, board_vehicle, drive_vehicle, offered)
from measures.walking import Walker
from measures.words import measurement_faults
from runner import ROOT
from runner.facts import TAGS
from runner.screens import POOL_DATA
from runner.source_numbers import source_in_numbers
from tests.common import check, place_read, read_file, replaced
from tests.made_up import PlayedGame, walking_sticks


class MadeUpRoad:
    """Simulate one player and one vehicle. The runner's stick commands move the player or the vehicle.
    WAIT sets the replacement delay in seconds for a map location with a 20-second default. A negative value
    disables replacement. STAYS keeps the old vehicle when its replacement arrives. BARS prevents boarding.
    A positive LEFT selects abandonment instead and gives its expected delay. GOES_AFTER lets the simulation use
    a different delay."""

    def __init__(self, engine, variant, wait=20, stays=False, bars=False, left=0, goes_after=None, wall=False):
        self.wall = wall        # (between the player and the vehicle)
        self.alone, self.goes_after = 0, left if goes_after is None else goes_after
        self.wait, self.stays, self.bars, self.sits, self.ahead, self.near = wait, stays, bars, False, 0.0, 6.0
        self.me, self.car, self.home, self.count = [8.0, 0.0], [0.0, 0.0], (0.0, 0.0, 0.0), 0
        self.held, self.vehicle_now = None, 0x10001
        self.objects = {0x10001: self.car}
        self.game = PlayedGame(engine, variant, players=1)
        self.probe = probe = Probe(None, self.game.names.get, lambda mem: None)
        self.mem, self.at, self.rules = self.game, self.game.names.get, 0x200
        self.goes, self.left, self.missed, self.index = True, left, int(left > 0), 3
        self.game.put(0x200 + NEAR_RULES, "<I", 0xa00)
        self.game.put(0xa00 + NEAR_BY, "<f", self.near)
        probe.mem, probe.pad_line, probe.control = self.game, self.line, lambda pad=None: (1, 0.0, 0.0)

    def line(self, text, pad=None):
        words = text.split()
        if words[0] == "stick" and words[1] == "left":
            self.ahead = float(words[3])
        elif words[0] == "down":
            self.held = self.probe.tick
        elif words[0] == "up" and self.held is not None and self.probe.tick - self.held >= 15:
            self.held = None
            if self.sits:
                self.sits, self.me = False, [self.car[0] + 2, 0.0]
            elif not self.bars and abs(self.me[0] - self.car[0]) < 3:
                self.sits = True

    def step(self, tick):
        """One tick of the made-up level."""
        # Walk towards the parked vehicle, drive it away, then walk away from it.
        way = 1 if self.sits or self.me[0] > self.car[0] and abs(self.car[0]) > 5 else -1
        body = self.car if self.sits else self.me
        body[0] += way * self.ahead * (0.3 if self.sits else 0.08)
        if self.sits:
            self.me = list(self.car)
        elif self.wall:
            self.me[0] = max(self.me[0], 6.0)

        # Movement runs every tick. The replacement clock advances once a second.
        if tick % 30:
            return
        off = abs(self.car[0]) if self.vehicle_now in self.objects and self.objects[self.vehicle_now] is self.car else 0
        if self.missed:
            near = self.sits or abs(self.me[0] - self.car[0]) < self.near or off <= 10
            self.alone = 0 if near else self.alone + 1
            if self.wait >= 0 and self.alone > self.goes_after:
                self.count, self.alone = 1, 0
        elif self.count == 0 and off > 1:
            self.count = self.wait
        if self.count > 0:
            self.count -= 1
            if self.count == 0 and (self.sits or abs(self.me[0] - self.car[0]) < self.near):
                self.count = 1
            elif self.count == 0:
                if not self.stays:
                    self.objects.pop(self.vehicle_now)
                self.vehicle_now = 0x20002
                self.objects[self.vehicle_now] = [0.0, 0.0]

    # Stand-ins for the methods of measures.game.Level and measures.vehicles.Vehicle.
    def carried(self, unit):
        return (1.0, 0.0, [0, 0], [], (self.me[0], self.me[1], 0.0))

    def place(self, index):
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

        class Stood:
            """The vehicle as it stood when the step first looked."""
            def __init__(this, level, index):
                this.first, this.home = self.vehicle_now, self.home
                for name in ("goes", "left", "missed", "index", "is_vehicle", "now"):
                    setattr(this, name, getattr(self, name))
        with replaced(Level=lambda probe: self, Vehicle=Stood, is_there=lambda level, index: index in self.objects,
                      sits_in=lambda level, unit: 0x10001 if self.sits else -1,
                      seat_of=lambda level, unit: "driver" if self.sits else None, feet=walking_sticks,
                      player_at=lambda probe, pad=None: 0, carries_something=lambda got, player: True,
                      offered=lambda probe, level: (0x10001, not self.bars) if not self.sits and abs(
                          self.me[0] - self.car[0]) < 3 else None,
                      Walker=type("Walker", (Walker,), {"astray": lambda this: None})):
            for tick in range(int(PROBE_MOST * 31)):
                self.probe.tick = self.game.tick = tick
                self.probe.now = tick / 30.0
                self.step(tick)
                self.probe.control = lambda pad=None: (
                    1, math.pi if self.me[0] > self.car[0] and abs(self.car[0]) < 5 else 0.0, 0.0)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
        return self.probe.results, tick


@check
def a_vehicle_is_tried_from_every_side():
    """Approach the driver's seat from different sides while facing the vehicle. Try both a vehicle that blocks
    the player and one low enough to walk onto. Check the eight-try limit when no driver can board.
    Without a total try limit the player must avoid the passenger seat. Ignore the nearer vehicle downstairs."""
    now = {}

    def seat():
        """The seat that is offered where the player stands."""
        way, looks = math.atan2(now["y"], now["x"]), math.atan2(-now["y"], -now["x"])
        far = math.hypot(now["x"], now["y"])
        if now["sits"] or far > 2.4 or now["low"] and far < 0.9:
            return None
        if now["other"] is not None and abs(angle_between(way, now["other"])) < 30:
            return "passenger"
        return ("driver" if now["side"] is not None and abs(angle_between(way, now["side"])) < 30
                         and abs(angle_between(looks, now["yaw"])) < 30
                else None)

    class Level:
        def carried(self, unit):
            return (1.0, 0.0, [0, 0], [], (now["x"], now["y"], 0.0))

        def place(self, index):
            return below if index == 0x10002 else (0.0, 0.0, 0.0)

        def places(self, kinds):
            return [MapPlace(index, 1, 20, [], 5, 0) for index in (3, 4)]
    below = (9.0, 9.0, -2.5)

    def line(text, pad=None):
        words = text.split()
        if words[0] == "stick":
            now[words[1]] = (float(words[2]), float(words[3]))
        elif words[0] == "down":
            now["held"] = now["tick"]
        elif words[0] == "up" and now["held"] is not None:
            now["tries"] += 1
            if now["sits"]:         # (the other seat: out of it)
                now["sits"] = None
            elif now["tick"] - now["held"] >= 15:
                now["sits"] = seat()
                now["tries"], now["others"] = now["tries"] - (now["sits"] == "passenger"), now["others"] + (
                    now["sits"] == "passenger")
            now["held"] = None
    with replaced(Vehicle=lambda level, index: types.SimpleNamespace(
            first=0x10000 + index - 2, home=below if index == 4 else (0.0, 0.0, 0.0), index=index, is_vehicle=lambda: True),
                  is_there=lambda level, index: True, sits_in=lambda level, unit: 0x10001 if now["sits"] else -1,
                  carries_something=lambda got, player: False, seat_of=lambda level, unit: now["sits"],
                  feet=walking_sticks,
                  offered=lambda probe, level: None if seat() is None else (0x10001, seat() == "driver")):
        # (the last two: a passenger's seat on the way to the driver's, which it gets out of again; and none but that)
        ways = ([(math.radians(a), None) for a in range(0, 360, 40)] +
                [(None, None), (math.radians(120), math.radians(24)), (None, math.radians(24))])
        for low, total, (side, other) in itertools.product((False, True), (8, None), ways):
            if side is None and total is None:
                continue            # (it goes on until its time is over)
            now.update(x=9.0, y=4.0, yaw=2.0, left=(0, 0), right=(0, 0), held=None, sits=None, side=side, other=other,
                       tries=0, below=9.0, tick=0, low=low, others=0)
            probe = Probe(None, lambda name: None, lambda mem: None)
            probe.pad_line, probe.control = line, lambda pad=None: (1, now["yaw"], 0.0)
            probe.tick, probe.now, wait, sits = 0, 0.0, lambda: True, None
            way = Boarding(probe, Level(), Walker(probe, 0), lambda: 1, 8, total)
            steps = way.run(500)
            for tick in range(4200):
                probe.tick = now["tick"] = tick
                probe.now = tick / 30.0
                now["yaw"] -= now["right"][0] * 0.12
                pace = now["left"][1] * 0.075
                x, y = now["x"] + math.cos(now["yaw"]) * pace, now["y"] + math.sin(now["yaw"]) * pace
                size = math.hypot(x, y)
                now["x"], now["y"] = (x, y) if size >= 1.3 or low else (x * 1.3 / size, y * 1.3 / size)
                now["below"] = min(now["below"], math.dist(below[:2], (now["x"], now["y"])))
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        sits = way.drives()
                        break
            assert (sits == (side is not None) and now["tries"] <= 8 and now["below"] > 4
                    and (total or not now["others"])), (low, total, side, tick, now, sits)


@check
def the_seat_a_player_is_offered_is_read():
    """What the game offers a player, out of a made-up record: a seat that steers, one that does not, another thing, and
    nothing; and the record, the list of seats and the flag are where the source has them."""
    game = PlayedGame(2, {})
    game.names.update({CONTROL: 0x110, OBJECTS: 0x114, TAGS: 0x118})
    # Object 0x21 points to a vehicle with tag 5. Its two seats differ in the can_steer flag.
    for at, value in ((0x110, 0x6000), (0x114, 0x120), (0x120 + POOL_DATA, 0x7400),
                      (0x7400 + 0x21 * HEADER_SIZE + 8, 0x7a00), (0x7a00, 0xe0010005), (0x118, 0x7b00),
                      (0x7b00 + 5 * 16 + 8, 0x7c00), (0x7c00 + SEATS_LISTED, 0x7f00 - SEAT_SIZE),
                      (0x7f00 - SEAT_SIZE, 0x8), (0x7f00, 0x804)):
        game.put(at, "<I", value)
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem, probe.pad = game, 1
    record, index = 0x6000 + CONTROL_FIRST + CONTROL_SIZE + OFFER, struct.unpack("<i", b"\x21\x00\x07\xe0")[0]
    for kind, seat, thing, want in ((5, 1, index, (index, True)), (5, 0, index, (index, False)),
                                    (6, 1, index, (index, True)), (8, 0, index, None), (0, 0, -1, None),
                                    (5, 1, -1, None)):
        game.put(record, "<hhi", kind, seat, thing)
        assert offered(probe, Level(probe)) == want, (kind, seat, thing, offered(probe, Level(probe)))

    def text(*path):
        return read_file(os.path.join(ROOT, *path))
    builder, interaction = "src/player_control_action_builder.cpp", "src/player_interaction.cpp"
    offer = re.search(r"player_find_interaction_target\(\w+, &?(\w+->\w+)\);", source_in_numbers(builder)).group(1)
    assert place_read(builder, offer, "s_player_control_action_state") == OFFER, offer
    code = source_in_numbers(interaction)
    assert re.findall(r"case ([123]):\s*candidate\.priority = (\d);", code) == [
        (str(rank), str(kind)) for rank, kind in enumerate(OFFERS_SEAT, 1)]
    # Match the <hhi layout in offered() to the game's priority, seat index and object index.
    seat = re.search(r"(?:\*\(short \*\)&)?(candidate\.\w+) = \(short\)seat_index;", code).group(1)
    assert [place_read(interaction, words, "s_target_candidate")
            for words in ("candidate.priority", seat, "candidate.object_index")] == [0, 2, 4], seat
    code = text("include", "units.h")
    assert (re.search(r"struct s_seat_definition_flags\s*\{\s*dword hides_rider : 1;"
                      r"\s*dword \w+ : 1;\s*dword can_steer : 1;", code)
            and STEERS == 1 << 2)
    assert "CHECK_SIZE(s_unit_seat_definition, 0x%x);" % SEAT_SIZE in code
    assert ("CHECK_OFFSET(s_unit_definition, unit.seats.address, 0x%x);" % SEATS_LISTED
            in text("include", "object_tag_definitions.h"))
    assert ("#define UNIT_SEATS(definition) (*(s_unit_seat_definition **)((definition) + "
            "offsetof(s_unit_definition, unit.seats.address)))" in text("src", "unit_object_type.cpp"))


@check
def the_vehicle_steps_judge_a_made_up_level():
    """Check that {game drives N} detects late, forbidden or missing replacements and an old vehicle
    that stays behind. Check that {game boards N} enforces each game type's rule for objective carriers."""
    for value, wait, stays, wrong in ((0, 20, False, []), (2, 10, False, []), (3, 40, False, []), (1, -1, False, []),
                                      (0, 40, False, ["the wait", "the next vehicle"]),
                                      (1, 20, False, ["the wait", "the next vehicle"]),
                                      (0, -1, False, ["the wait", "the next vehicle"]), (0, 20, True, ["the place"])):
        road = MadeUpRoad(2, {0x4b: value}, wait, stays)
        results, ticks = road.play(drive_vehicle(road.probe, 14))
        assert results and [w.split(",")[0] for w in measurement_faults(results)] == wrong, (
                value, wait, stays, ticks, results)
    # (the last: a vehicle that comes where none may, long after the time the map gives the place)
    for value, wait, left, goes_after, wrong in (
            (0, 20, 25, 25, []), (3, 40, 25, 25, []), (1, -1, 25, 25, []), (0, 20, 25, 50, ["the next vehicle"]),
            (1, 20, 25, 25, ["the next vehicle"]), (1, 20, 90, 90, ["the next vehicle"])):
        road = MadeUpRoad(2, {0x4b: value}, wait, left=left, goes_after=goes_after)
        results, ticks = road.play(drive_vehicle(road.probe, 14))
        assert results and [w.split(",")[0] for w in measurement_faults(results)] == wrong, (
                value, wait, left, goes_after, ticks, results)
    for engine, setting in RIDES.items():
        for on, bars, right in ((1, False, True), (0, True, True), (1, True, False), (0, False, False)):
            road = MadeUpRoad(engine, {setting: on}, bars=bars)
            results, ticks = road.play(board_vehicle(road.probe, 4))
            assert (results and [w.split(",")[0] for w in measurement_faults(results)] ==
                            ([] if right else ["the driver's seat"])), (engine, on, bars, results)
    # (a carrier that never comes to a vehicle has not been kept out of one)
    road = MadeUpRoad(ODDBALL, {0x2e: 0}, bars=True, wall=True)
    results, ticks = road.play(board_vehicle(road.probe, 4))
    assert ([w.split(",")[0] for w in measurement_faults(results)] == ["the driver's seat"]
            and "0 tries" in str(results)), (ticks, results)
    code = read_file(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp"))
    code = code[code.index("static inline bool game_engine_carrier_barred_from_vehicles()"):][:500]
    order = [code.index(words) for words in (
            "mode == _match_engine_capture_the_flag || mode == _match_engine_assault",
            "!g_current_game->flag_and_bomb_rules.carrier_can_use_vehicles", "mode == _match_engine_oddball",
            "!g_current_game->oddball_rules.carrier_can_use_vehicles")]
    assert order == sorted(order), order
    assert [FIELDS[RIDES[e]][2] for e in (CTF, ASSAULT, ODDBALL)] == [4, 4, 0]
