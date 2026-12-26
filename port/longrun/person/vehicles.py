"""The vehicles near by: each kind of seat, and one that lies on its back."""

import math
import struct

from person.body import (
    DRIVEN, FREE_SEAT, PARENT, PLACE, POOL_DATA, ROOF, TURN_OVER, VEHICLE, VEHICLE_TYPE, Reading, definition, roof, thing)
from rules.presses import AT_THE_GUN, DRIVES, GETS_IN, GETS_OUT, SITS_BESIDE, UPRIGHT

# ---- the physics library's bodies: a thing's number among them; the size of one's record, where that has the list of its parts, a part
# its body, that its motion, and that its speed along each axis and round it
BODIES, BODY, BODY_SIZE = "g_havok_components", 0xb4, 0xa0
PARTS, PART_BODY, MOTION, FLIES, TUMBLES = 0x70, 0x40, 0x3c, 0x40, 0x50
THROW, SPINS = 4.0, (2.0, 2.5, 1.6, 3.0)        # what throws a vehicle up, and turns it half round until it lands: one after another


class Vehicles:
    def vehicles(self):
        """The vehicles near by that go over land, and the guns on them: [(how far, handle, place)], {a gun's handle: its vehicle's}.
        (A gun on a vehicle is a thing of its own, whose gunner sits on a first seat too.)"""
        m = self.game.memory

        def driven(address, raw):
            return m.word(definition(m, raw) + VEHICLE_TYPE, "<h") in DRIVEN
        near = self.about(VEHICLE, driven, 6)[:4]
        carriers = {handle for _, handle, _ in near}
        return near, {handle: carrier for handle, _, raw in self.things(VEHICLE)
                      for carrier in [struct.unpack_from("<I", raw, PARENT)[0]] if carrier in carriers}

    def sit(self, near, wanted, presses):
        """PRESSES at the first seat that is WANTED (a rule for a reading) and that the game offers, at one of the vehicles NEAR. It
        offers a seat on its own side of the vehicle alone, and to a player who looks that way, so this goes round each one, and
        a second time between the first round's places."""
        def offers(at):
            return at.there and at.offer == FREE_SEAT and wanted(at)

        def offered():
            return offers(Reading(self.game))
        for _, _, place in near:
            if not (yield from self.go_to(place, 1.5, 15, until=offered)) and not offered():
                yield from self.by_the_floors(place, until=offered)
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
        """Each kind of seat of a vehicle, and a vehicle that lies on its back. (Each rule looks among the vehicles as they are found
        for its own turn: the one before may have driven one away.)"""
        def of(at):
            return at.target & 0xffffffff
        for name, wanted, presses in (
                ("driver's seat", lambda at: at.seat == 0 and of(at) in [handle for _, handle, _ in near], DRIVES),
                ("seat beside the driver", lambda at: at.seat > 0 and of(at) in guns.values(), SITS_BESIDE),
                ("gun", lambda at: of(at) in guns, AT_THE_GUN)):
            near, guns = self.vehicles()
            if presses is not DRIVES:
                near = [vehicle for vehicle in near if vehicle[1] in guns.values()]
            if not (yield from self.sit(near, wanted, presses)):
                self.fault("no vehicle near by offered its %s (%d tried): e held at one was not tried" % (name, len(near)))
        yield from self.lies_on_its_back()

    def lies_on_its_back(self):
        """A vehicle turned over, as a blast does it, and set upright by the player. It is weighed for the kind that carries a gun;
        another can land on its feet. (The game throws the driver out of a vehicle on its back, but not every time.)"""
        near, guns = self.vehicles()
        near = [vehicle for vehicle in near if vehicle[1] in guns.values()]
        if not (yield from self.sit(near, lambda at: at.seat == 0 and at.target & 0xffffffff in [v[1] for v in near], (GETS_IN,))):
            self.fault("no vehicle near by offered its driver's seat again (%d tried): none was turned over" % len(near))
            return
        at = Reading(self.game)
        vehicle, self.game.watched = thing(self.game.memory, at.objects, at.rides), at.rides
        if not (yield from self.turned_over(vehicle)):
            self.fault("no push turned the vehicle over")
            return
        at = Reading(self.game)
        if at.there and at.rides != -1:
            yield from self.one_by_one((GETS_OUT,))
        yield from self.to_the_overturned(vehicle)
        yield from self.one_by_one(UPRIGHT)

    def turned_over(self, vehicle):
        """The vehicle pushed up and spun, as a blast does it, until it lies on its back. The push goes into its physics body while it
        is driven: a body at rest takes none."""
        m = self.game.memory
        for push, spin in enumerate(SPINS, 1):
            component = m.pointed(BODIES, POOL_DATA) + (m.word(vehicle + BODY) & 0xffff) * BODY_SIZE
            motion = m.word(m.word(m.word(component + PARTS) + PART_BODY) + MOTION)
            self.say("+0 press w 1.5")
            yield from self.until(lambda: math.hypot(*struct.unpack("<2f", m.bytes(motion + FLIES, 8))) > 1, 8)
            ahead = struct.unpack("<3f", m.bytes(vehicle + ROOF - 12, 12))
            m.poke(motion + FLIES + 8, struct.pack("<f", THROW))                        # up off the ground
            m.poke(motion + TUMBLES, struct.pack("<3f", *(spin * a for a in ahead)))    # and round the way it looks
            if (yield from self.steadily(lambda at: roof(m, vehicle) < -0.3, 1.5, 4)):
                self.note("PUSHED %d times: its upper side points %.2f up" % (push, roof(m, vehicle)))
                return True
        return False

    def to_the_overturned(self, vehicle):
        """To the vehicle on its back, until the game offers to turn it over. (It can come down on the player, who dies of it.)"""
        def offers(at):
            return at.there and at.offer == TURN_OVER

        def offered():
            return offers(Reading(self.game))
        for _ in range(3):
            place = struct.unpack("<3f", self.game.memory.bytes(vehicle + PLACE, 12))
            if not (yield from self.go_to(place, 1.0, 20, until=offered)) and not offered():
                yield from self.by_the_floors(place, until=offered)
            if (yield from self.steadily(offers, 1)):
                break
