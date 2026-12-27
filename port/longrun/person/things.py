"""The things that lie about, and the weapons among them that the player takes."""

import math
import struct

from person.body import (
    EITHER_HAND, KIND_FLAGS, OBJECTS, PARENT, PLACE, POOL_HIGH_WATER, POOL_DATA, IGNORED_BODY, WEAPON,
    Reading, definition, thing)
from rules.presses import SWAPS, TAKES


class Things:
    def things(self, wanted):
        """Every thing of a kind: its handle, its address and the beginning of its record."""
        m = self.game.memory
        table = m.pointed(OBJECTS, POOL_DATA)
        for i in range(max(0, min(m.pointed(OBJECTS, POOL_HIGH_WATER, "<i") or 0, 2048))):
            head = m.bytes(table + 12 * i, 12)
            salt, _, kind, _, address = struct.unpack("<HBBII", head) if head else (0,) * 5
            raw = m.bytes(address, 0x80) if salt and kind == wanted and address else None
            if raw:
                yield salt << 16 | i, address, raw

    def about(self, wanted, rule=lambda address, raw: True, floor=2.5):
        """Return uncarried objects of kind WANTED as (distance, handle, position), nearest first.
        Keep objects less than FLOOR above or below the player for which RULE(address, raw) is true."""
        at, got = Reading(self.game), []
        for handle, address, raw in self.things(wanted):
            place = struct.unpack_from("<3f", raw, PLACE)
            if struct.unpack_from("<i", raw, PARENT)[0] == -1 and rule(address, raw) and \
                    abs(place[2] - at.place[2]) < floor:
                got.append((math.dist(place, at.place), handle, place))
        return sorted(got)

    def lying(self, flag=0, carried=False):
        """Return nearby weapons with all FLAG bits set, nearest first, in about() order.
        Exclude the kind in the right hand. With CARRIED, exclude every kind the player carries,
        since the game can take just the ammunition. Also exclude weapons still ignoring this player after a drop
        (player_interaction_consider_weapon in src/player_interaction.cpp)."""
        m, at = self.game.memory, Reading(self.game)
        # The first word of an object identifies its kind.
        mine = {m.word(thing(m, at.objects, w)) for i, w in enumerate(at.weapons)
                if w != -1 and (carried or i == at.right)}

        def other(address, raw):
            return struct.unpack_from("<I", raw, 0)[0] not in mine and \
                m.word(address + IGNORED_BODY, "<i") != at.unit and \
                (m.word(definition(m, raw) + KIND_FLAGS) or 0) & flag == flag
        return self.about(WEAPON, other)

    def second_weapon(self):
        """Try to pick up a weapon that the player can hold in the left hand.
        Return True when the left hand holds a weapon. Otherwise report a fault and return False."""
        tried = set()
        while len(tried) < 8:
            near = [w for w in self.lying(EITHER_HAND) if w[1] not in tried]
            if not near:
                break
            tried.add(near[0][1])
            if not (yield from self.go_to(near[0][2], seconds=25)):
                continue
            self.say(*TAKES[0][1])
            yield from self.wait(3.5)
            if Reading(self.game).left >= 0:
                self.judged(TAKES[0][0], None)
                return True
        self.fault("no weapon near by came into the left hand (%d tried)" % len(tried))
        return False

    def swap_at_one(self):
        """Tests whether holding E swaps the player's weapon for one on the ground.
        Approaches weapons in turn until the game consistently offers the one the player approached."""
        tried = set()
        while len(tried) < 6:
            near = [w for w in self.lying(carried=True) if w[1] not in tried]
            if not near:
                break
            _, handle, place = near[0]
            tried.add(handle)
            if not (yield from self.go_to(place, seconds=25)):
                continue
            yield from self.wait(1)
            # The weapon may have rolled while the player approached.
            place = next((w[2] for w in self.lying(carried=True) if w[1] == handle), place)
            yield from self.go_to(place, 0.3, 15, slowly=True)
            if (yield from self.steadily(lambda at: at.there and at.target & 0xffffffff == handle)):
                yield from self.one_by_one(SWAPS)
                return
            self.note("the weapon walked to is not what the game has in reach")
        self.fault("no weapon near by came into reach (%d tried): e held at one was not tried" % len(tried))
