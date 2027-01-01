"""Finds the small creatures that come in swarms. They run at the unit and can burst against its shield,
on easy each for a seventh of its shield. A creature can also attach to a suitable dead biped and revive it.

One actor can lead a whole swarm, and that actor has no unit (swarm.h). A swarm can also have no leader.
So the creatures are looked up in the pool of objects, and each is kept like an actor (enemies.py),
with SWARM for its squad."""
import struct

from driver.enemies import Actor, SWARM
from driver.objects import INDEX_MASK, PLACE, has_parent, valid_place

CREATURE = 12               # its sort in the pool (include/objects/object_kinds.h)
# Team, controller type (0 for a swarm, 1 for a flock), offset of the creature's AI record, ticks until destruction,
# body vitality and record size (creature_datum.h). RECORD_ACTOR locates the actor in the AI record.
TEAM, LEADER, RECORD, GOING, LEFT, SIZE = 0x12e, 0x134, 0x13a, 0x206, 0xec, 0x208
RECORD_ACTOR = 4


class Swarms:
    """The creatures that are about."""

    def swarmers(self, reads, sights):
        """Each active swarm creature with body left, no destruction timer and no parent, as an actor.
        It shares the swarm leader's sight reading, or has None if there is no leader or no reading."""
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
