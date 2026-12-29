"""Finds the small creatures that come in swarms. They run at the unit and can burst against its shield,
on easy each for a seventh of its shield. A creature can also attach to a suitable dead biped and revive it.

One actor can lead a whole swarm, and that actor has no unit (swarm.h). A swarm can also have no leader.
So the creatures are looked up in the pool of objects, and each is kept like an actor (enemies.py),
with SWARM for its squad."""
import struct

from driver.enemies import Actor, SWARM
from driver.objects import INDEX_MASK, PLACE, has_parent, valid_place

CREATURE = 12               # its sort in the pool (include/objects/object_kinds.h)
# its team, who leads it (0 a swarm, 1 a flock that harms nobody), where its record of the swarm begins, the ticks until
# it is gone once it has burst, and what is left of it (creature_datum.h); and in the record of the swarm the
# actor of it
TEAM, LEADER, RECORD, GOING, LEFT, SIZE = 0x12e, 0x134, 0x13a, 0x206, 0xec, 0x208
RECORD_ACTOR = 4


class Swarms:
    """The creatures that are about."""

    def swarmers(self, reads, sights):
        """Every creature of a swarm that is alive and on no body, as an actor. It shares the swarm leader's
        sight reading, or has None if there is no leader or no reading."""
        got = []
        for handle, active, sort, at in self.pool(reads):
            raw = self.memory(at, SIZE) if active and sort == CREATURE and at else None
            if raw is None or struct.unpack_from("<i", raw, LEADER)[0] != 0 or \
                    struct.unpack_from("<h", raw, GOING)[0] or has_parent(raw):
                continue
            place, left = struct.unpack_from("<3f", raw, PLACE), struct.unpack_from("<f", raw, LEFT)[0]
            if left <= 0.0 or not valid_place(place):
                continue
            actor = self.memory(at + struct.unpack_from("<h", raw, RECORD)[0] + RECORD_ACTOR, 4)
            sight = sights.get(struct.unpack("<I", actor)[0] & INDEX_MASK) if actor else None
            got.append(Actor(handle, SWARM, struct.unpack_from("<h", raw, TEAM)[0], place, sight, left))
        return got
