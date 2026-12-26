"""The things that lie about, and the weapons among them that the player takes."""

import math
import struct

from person.body import (
    EITHER_HAND, KIND_FLAGS, OBJECTS, PARENT, PLACE, POOL_COUNT, POOL_DATA, PUT_DOWN_BY, WEAPON, Reading, definition, thing)
from rules.presses import SWAPS, TAKES


class Things:
    def things(self, wanted):
        """Every thing of a kind: its handle, its address and the beginning of its record."""
        m = self.game.memory
        table = m.pointed(OBJECTS, POOL_DATA)
        for i in range(max(0, min(m.pointed(OBJECTS, POOL_COUNT, "<i") or 0, 2048))):
            head = m.bytes(table + 12 * i, 12)
            salt, _, kind, _, address = struct.unpack("<HBBII", head) if head else (0,) * 5
            raw = m.bytes(address, 0x80) if salt and kind == wanted and address else None
            if raw:
                yield salt << 16 | i, address, raw

    def about(self, wanted, rule=lambda address, raw: True, floor=2.5):
        """The things of a kind, not more than FLOOR higher or lower, that nothing carries and RULE takes, the nearest first:
        [(how far, handle, place)]."""
        at, got = Reading(self.game), []
        for handle, address, raw in self.things(wanted):
            place = struct.unpack_from("<3f", raw, PLACE)
            if struct.unpack_from("<i", raw, PARENT)[0] == -1 and rule(address, raw) and abs(place[2] - at.place[2]) < floor:
                got.append((math.dist(place, at.place), handle, place))
        return sorted(got)

    def lying(self, flag=0, carried=False):
        """The weapons that lie about, of another kind than the one in the hand (CARRIED: than any the player has, as of one on the
        back the game takes the rounds alone) and with FLAG among their kind's, the nearest first: [(how far, handle, place)]. The
        one the player has just put down is none: the game offers it to nobody who let it go last (player_interaction_consider_weapon,
        src/player_interaction.cpp)."""
        m, at = self.game.memory, Reading(self.game)
        mine = {m.word(thing(m, at.objects, w)) for i, w in enumerate(at.weapons)                 # (an object begins with its kind)
                if w != -1 and (carried or i == at.right)}

        def other(address, raw):
            return struct.unpack_from("<I", raw, 0)[0] not in mine and m.word(address + PUT_DOWN_BY, "<i") != at.unit and \
                (m.word(definition(m, raw) + KIND_FLAGS) or 0) & flag == flag
        return self.about(WEAPON, other)

    def second_weapon(self):
        """A weapon off the ground into the left hand, one of a kind that can be held so."""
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
        """E held at a weapon on the ground, the first one that the game itself has as the thing in reach."""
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
            place = next((w[2] for w in self.lying(carried=True) if w[1] == handle), place)     # (one can roll on)
            yield from self.go_to(place, 0.3, 15, slowly=True)
            if (yield from self.steadily(lambda at: at.there and at.target & 0xffffffff == handle)):
                yield from self.one_by_one(SWAPS)
                return
            self.note("the weapon walked to is not what the game has in reach")
        self.fault("no weapon near by came into reach (%d tried): e held at one was not tried" % len(tried))
