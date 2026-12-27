"""Finds the small creatures that come in swarms. They run at the unit and burst on it, on easy each for a seventh of
its shield, and one that reaches a dead body gets it up again as an enemy.

A whole swarm is one actor for the game, and that actor has no unit (include/swarm.h). So the creatures are looked up in
the pool of objects, and each is kept like an actor (enemies.py), with SWARM for its squad."""
import struct

from driver.enemies import Actor, SWARM
from driver.objects import NONE, PARENT, PLACE

CREATURE = 12               # its sort in the pool (include/object_kinds.h)
# its team, who leads it (0 a swarm, 1 a flock that harms nobody), where its record of the swarm begins, the ticks until
# it is gone once it has burst, and what is left of it (include/creature_datum.h); and in the record of the swarm the
# actor of it
TEAM, LEADER, RECORD, GOING, LEFT, SIZE = 0x12e, 0x134, 0x13a, 0x206, 0xec, 0x208
RECORD_ACTOR = 4


class Swarms:
    """The creatures that are about."""

    def swarmers(self, reads, sights):
        """Every creature of a swarm that is alive and on no body, as an actor. It sees the unit as well as the swarm's
        actor does."""
        got = []
        for handle, active, sort, at in self.pool(reads):
            raw = self.memory(at, SIZE) if active and sort == CREATURE and at else None
            if raw is None or struct.unpack_from("<i", raw, LEADER)[0] != 0 or \
                    struct.unpack_from("<h", raw, GOING)[0] or struct.unpack_from("<I", raw, PARENT)[0] & NONE != NONE:
                continue
            place, left = struct.unpack_from("<3f", raw, PLACE), struct.unpack_from("<f", raw, LEFT)[0]
            if left <= 0.0 or any(x != x or abs(x) > 1e5 for x in place):
                continue
            actor = self.memory(at + struct.unpack_from("<h", raw, RECORD)[0] + RECORD_ACTOR, 4)
            sight = sights.get(struct.unpack("<I", actor)[0] & NONE) if actor else None
            got.append(Actor(handle, SWARM, struct.unpack_from("<h", raw, TEAM)[0], place, sight, left))
        return got
