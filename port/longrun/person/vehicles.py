"""Test the driver's seat, the passenger seat and the mounted gun of nearby vehicles.
Overturn a vehicle and test whether the player can set it upright."""

import math
import struct
from functools import partial

from person.body import (
    DRIVEN, FREE_SEAT, PARENT, PLACE, POOL_DATA, TURN_OVER, VEHICLE, VEHICLE_TYPE,
    Reading, definition, roof, thing)
from person.things import target_handle
from rules.presses import AT_THE_GUN, DRIVES, GETS_IN, GETS_OUT, SITS_BESIDE, UPRIGHT

FORWARD = 0x70                  # s_object_common_datum.forward in include/objects/object_datum.h
VECTOR = struct.Struct("<3f")
HORIZONTAL_VELOCITY = struct.Struct("<2f")

# BODY gives the object's index in the physics component pool.
# Follow the component's PARTS to a rigid body, then its MOTION to linear and angular velocity.
BODIES, BODY, BODY_SIZE = "g_physlib_components", 0xb4, 0xa0
PARTS, PART_BODY, MOTION = 0x70, 0x40, 0x3c
LINEAR_VELOCITY, ANGULAR_VELOCITY = 0x40, 0x50
THROW, SPINS = 4.0, (2.0, 2.5, 1.6, 3.0)        # Upward speed and the spin rates to try in order.
OVERTURNED_UP_LIMIT = -0.3


def seat_drives(at, candidates):
    """Return whether the offer is for seat zero of one of the candidate vehicles."""
    return at.seat == 0 and target_handle(at) in (handle for _, handle, _ in candidates)


def find_armed_vehicles(candidates, guns):
    """Keep the vehicles that carry a mounted gun, nearest first."""
    return [vehicle for vehicle in candidates if vehicle[1] in guns.values()]


class Vehicles:
    def vehicles(self):
        """Return up to four nearby land vehicles as (distance, handle, position), nearest first,
        and a mapping from each mounted gun's handle to its vehicle's handle.
        A mounted gun is a separate object with its own seat."""
        m = self.game.memory

        def driven(address, raw):
            return m.word(definition(m, raw) + VEHICLE_TYPE, "<h") in DRIVEN
        candidates = self.nearby(VEHICLE, driven, max_height_difference=6)[:4]
        carriers = {handle for _, handle, _ in candidates}
        guns = {}
        for handle, _, raw in self.things(VEHICLE):
            carrier, = struct.unpack_from("<I", raw, PARENT)
            if carrier in carriers:
                guns[handle] = carrier
        return candidates, guns

    def approach_vehicle(self, place, stopping_distance, seconds, offered):
        """Try a direct walk, then follow the floors if still too far away and the offer has not appeared."""
        if not (yield from self.go_to(place, stopping_distance, seconds, until=offered)) and not offered():
            yield from self.by_the_floors(place, until=offered)

    def offer_checks(self, code, wanted=lambda at: True):
        """Return two functions that tell whether the game offers CODE to a player with a body, and WANTED(reading) holds: one for
        a reading that it is given, and one that takes a reading of its own."""
        def offers(at):
            return at.there and at.offer == code and wanted(at)

        def offered():
            return offers(Reading(self.game))

        return offers, offered

    def sit(self, candidates, wanted, presses):
        """Run PRESSES at the first free seat offered by a vehicle in CANDIDATES
        for which WANTED(reading) is true.
        The offer depends on position and view. Try eight points around each vehicle, then the gaps between them.
        Return whether the player gets a steady offer and tries the presses."""
        offers, offered = self.offer_checks(FREE_SEAT, wanted)
        for _, _, place in candidates:
            yield from self.approach_vehicle(place, 1.5, 15, offered)
            for side in [*range(8), *(i + 0.5 for i in range(8))]:
                x, y = 1.2 * math.cos(side * math.pi / 4), 1.2 * math.sin(side * math.pi / 4)
                yield from self.go_to((place[0] + x, place[1] + y, place[2]), 0.4, 6, until=offered)
                if not offered():
                    yield from self.face(place)
                if offered() and (yield from self.steadily(offers, within=2)):
                    yield from self.one_by_one(presses)
                    return True
        return False

    def ride(self):
        """Test each seat, then an overturned vehicle. Find vehicles afresh after each test as one may have moved."""
        for name, rule, presses in (
                ("driver's seat", lambda candidates, guns, at: seat_drives(at, candidates), DRIVES),
                ("seat beside the driver",
                 lambda candidates, guns, at: at.seat > 0 and target_handle(at) in guns.values(), SITS_BESIDE),
                ("gun", lambda candidates, guns, at: target_handle(at) in guns, AT_THE_GUN)):
            candidates, guns = self.vehicles()
            if presses is not DRIVES:
                candidates = find_armed_vehicles(candidates, guns)
            wanted = partial(rule, candidates, guns)
            if not (yield from self.sit(candidates, wanted, presses)):
                self.fault("no vehicle near by offered its %s (%d tried): e held at one was not tried" %
                           (name, len(candidates)))
        yield from self.overturn_and_set_upright()

    def overturn_and_set_upright(self):
        """Overturn a vehicle and test whether the player can set it upright.
        The push is tuned for vehicles with mounted guns. The driver may need to get out after landing."""
        candidates, guns = self.vehicles()
        candidates = find_armed_vehicles(candidates, guns)
        if not (yield from self.sit(candidates, lambda at: seat_drives(at, candidates), (GETS_IN,))):
            self.fault("no vehicle near by offered its driver's seat again (%d tried): none was turned over" %
                       len(candidates))
            return
        at = Reading(self.game)
        vehicle, self.game.watched = thing(self.game.memory, at.objects, at.rides), at.rides
        if not (yield from self.push_until_overturned(vehicle)):
            self.fault("no push turned the vehicle over")
            return
        at = Reading(self.game)
        if at.there and at.rides != -1:
            yield from self.one_by_one((GETS_OUT,))
        yield from self.to_the_overturned(vehicle)
        yield from self.one_by_one(UPRIGHT)

    def push_until_overturned(self, vehicle):
        """Push the vehicle upward and spin it about its forward axis.
        Wait up to eight seconds for motion before each push. Try the push even if the wait expires.
        A body at rest ignores the push. Return True if the vehicle stays upside down for 1.5 game seconds."""
        m = self.game.memory

        def moving(velocity):
            """Return whether the vehicle is moving fast enough for the push."""
            horizontal = m.bytes(velocity, HORIZONTAL_VELOCITY.size)
            return math.hypot(*HORIZONTAL_VELOCITY.unpack(horizontal)) > 1

        for push, spin in enumerate(SPINS, 1):
            component = m.pointed(BODIES, POOL_DATA) + (m.word(vehicle + BODY) & 0xffff) * BODY_SIZE
            motion = m.word(m.word(m.word(component + PARTS) + PART_BODY) + MOTION)
            velocity = motion + LINEAR_VELOCITY
            self.say("+0 press w 1.5")
            yield from self.until(partial(moving, velocity), 8)
            ahead = VECTOR.unpack(m.bytes(vehicle + FORWARD, VECTOR.size))
            m.poke(velocity + HORIZONTAL_VELOCITY.size, struct.pack("<f", THROW))       # up off the ground
            m.poke(motion + ANGULAR_VELOCITY, VECTOR.pack(*(spin * a for a in ahead)))           # and round the way it looks
            if (yield from self.steadily(lambda at: roof(m, vehicle) < OVERTURNED_UP_LIMIT, 1.5, 4)):
                self.note("PUSHED %d times: its upper side points %.2f up" % (push, roof(m, vehicle)))
                return True
        return False

    def to_the_overturned(self, vehicle):
        """Approach the overturned vehicle and wait for a steady offer to flip a vehicle.
        Try up to three times. Read the vehicle's position again on each try because it may land on the player
        and kill them."""
        offers, offered = self.offer_checks(TURN_OVER)
        for _ in range(3):
            place = VECTOR.unpack(self.game.memory.bytes(vehicle + PLACE, VECTOR.size))
            yield from self.approach_vehicle(place, 1.0, 20, offered)
            if (yield from self.steadily(offers, 1)):
                break
