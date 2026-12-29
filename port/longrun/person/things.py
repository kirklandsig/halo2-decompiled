"""The things that lie about, and the weapons among them that the player takes."""

import math
import struct

from person.body import (
    EITHER_HAND, KIND_FLAGS, OBJECT_HEADER, OBJECTS, PARENT, PLACE, POOL_HIGH_WATER, POOL_DATA, IGNORED_BODY, WEAPON,
    Reading, definition, thing)
from rules.presses import SWAPS, TAKES

OBJECT_SEARCH_LIMIT = 2048
OBJECT_PREFIX_SIZE = 0x80


def target_handle(at):
    """Read the signed target as an unsigned object handle for comparison with things()."""
    return at.target & 0xffffffff


class Things:
    def things(self, wanted):
        """Yield each object of the requested kind with its handle, address and record prefix.
        The handle combines the slot's current identifier in the high half and its index in the low half."""
        m = self.game.memory
        table = m.pointed(OBJECTS, POOL_DATA)
        high_water = m.pointed(OBJECTS, POOL_HIGH_WATER, "<i") or 0
        for i in range(min(high_water, OBJECT_SEARCH_LIMIT)):
            head = m.bytes(table + OBJECT_HEADER.size * i, OBJECT_HEADER.size)
            if not head:
                continue
            identifier, kind, address = OBJECT_HEADER.unpack(head)
            if not identifier or kind != wanted or not address:
                continue
            raw = m.bytes(address, OBJECT_PREFIX_SIZE)
            if raw:
                yield identifier << 16 | i, address, raw

    def nearby(self, wanted, rule=lambda address, raw: True, max_height_difference=2.5):
        """Return uncarried objects of kind WANTED as (distance, handle, position), nearest first.
        Keep objects less than max_height_difference above or below the player for which RULE(address, raw) is true."""
        at, got = Reading(self.game), []
        for handle, address, raw in self.things(wanted):
            place = struct.unpack_from("<3f", raw, PLACE)
            if struct.unpack_from("<i", raw, PARENT)[0] == -1 and rule(address, raw) and \
                    abs(place[2] - at.place[2]) < max_height_difference:
                got.append((math.dist(place, at.place), handle, place))
        return sorted(got)

    def lying(self, flag=0, exclude_carried_kinds=False):
        """Return nearby weapons with all FLAG bits set, nearest first, in nearby() order.
        Exclude the kind in the right hand. With exclude_carried_kinds, exclude every kind the player carries,
        since the game can take just the ammunition. Also exclude weapons still ignoring this player after a drop
        (player_interaction_consider_weapon in src/players/player_interaction.cpp)."""
        m, at = self.game.memory, Reading(self.game)
        # The first word of an object identifies its kind.
        mine = {m.word(thing(m, at.objects, w)) for i, w in enumerate(at.weapons)
                if w != -1 and (exclude_carried_kinds or i == at.right)}

        def other(address, raw):
            return struct.unpack_from("<I", raw, 0)[0] not in mine and \
                m.word(address + IGNORED_BODY, "<i") != at.unit and \
                (m.word(definition(m, raw) + KIND_FLAGS) or 0) & flag == flag
        return self.nearby(WEAPON, other)

    def approach_weapon(self, tried, limit, **filters):
        """Return the first weapon reached as (handle, position), or None after LIMIT tries or no more candidates.
        Search again after each walk and count even unreachable weapons in TRIED."""
        while len(tried) < limit:
            weapon = next((w for w in self.lying(**filters) if w[1] not in tried), None)
            if weapon is None:
                break
            _, handle, place = weapon
            tried.add(handle)
            if (yield from self.go_to(place, seconds=25)):
                return handle, place
        return None

    def second_weapon(self):
        """Try to pick up a weapon that the player can hold in the left hand.
        Return True when the left hand holds a weapon. Otherwise report a fault and return False."""
        inputs, lines, _ = TAKES[0]
        tried = set()
        while (yield from self.approach_weapon(tried, limit=8, flag=EITHER_HAND)):
            self.say(*lines)
            yield from self.wait(3.5)
            if Reading(self.game).left >= 0:
                self.judged(inputs, None)
                return True
        self.fault("no weapon near by came into the left hand (%d tried)" % len(tried))
        return False

    def swap_at_one(self):
        """Tests whether holding E swaps the player's weapon for one on the ground.
        Approaches weapons in turn until the game consistently offers the one the player approached."""
        tried = set()
        while True:
            weapon = yield from self.approach_weapon(tried, limit=6, exclude_carried_kinds=True)
            if weapon is None:
                break
            handle, place = weapon
            yield from self.wait(1)
            # The weapon may have rolled while the player approached.
            place = next((w[2] for w in self.lying(exclude_carried_kinds=True) if w[1] == handle), place)
            yield from self.go_to(place, 0.3, 15, slowly=True)
            if (yield from self.steadily(lambda at: at.there and target_handle(at) == handle)):
                yield from self.one_by_one(SWAPS)
                return
            self.note("the weapon walked to is not what the game has in reach")
        self.fault("no weapon near by came into reach (%d tried): e held at one was not tried" % len(tried))
