"""The objects of the level that the driver looks up in the game's pool of them: vehicles, and what stands round a
place."""
import collections
import math
import struct

from driver import levels, watches
from driver.geometry import flat
from driver.levels import level4
from driver.watches import triple

NONE = 0xffff               # the low half of a handle to nothing
UNIT, VEHICLE = 0, 1        # sorts of an object
STANDING = (0, 1, 6, 7, 11)                 # units, vehicles, scenery, machines and crates
PLACE, PARENT, CHILD, NEXT, SEAT = 0x64, 0x14, 0x10, 0xc, 0x1fc             # fields of an object's record
WRECK, CLOSED = (0x10a, 4), (0x135, 0x10)   # flags of one that the game lets nobody into (vehicle_seat_can_take_unit)

# (up: how much of its upward axis is up, 1 as it stands)
Vehicle = collections.namedtuple("Vehicle", "handle kind place up speed sitting heading")


class Objects:
    """The pool, read at the moment it is asked for."""

    def pool(self, reads):
        """The pool's places as (handle, whether the object is on the level's lists, sort, address);
        () while it is not read."""
        at = reads.get(watches.POOL)
        raw = self.memory(at, 12 * watches.POOL_SIZE) if isinstance(at, int) else None
        if raw is None:
            return ()
        rows = (struct.unpack_from("<HBBII", raw, 12 * i) for i in range(watches.POOL_SIZE))
        return [(salt << 16 | i, flags & 1, sort, address) for i, (salt, flags, sort, _, address) in enumerate(rows)]

    def vehicles(self, reads, every=False):
        """The level's vehicles of the kinds the unit drives here that nobody drives; with every, those of any kind,
        driven or not. Of the first those that the game lets nobody into are left out, and kept in s["barred"] as
        (handle, kind, place, why)."""
        pool, types = self.pool(reads), reads.get(watches.VEHICLE_TYPES)
        used = [sort for _, listed, sort, _ in pool if listed]
        self.s["pool_seen"] = len(used), used.count(VEHICLE)
        if not pool or not isinstance(types, int):
            return []
        kinds, got, barred = self.vehicle_kinds(types, every), [], []
        for handle, listed, sort, at in pool:
            raw = self.memory(at, 0x138) if listed and sort == VEHICLE and at else None
            if raw is None or struct.unpack_from("<I", raw)[0] not in kinds or \
                    struct.unpack_from("<I", raw, PARENT)[0] & NONE != NONE:
                continue
            kind, place = kinds[struct.unpack_from("<I", raw)[0]], struct.unpack_from("<3f", raw, PLACE)
            ahead, up, speed = (struct.unpack_from("<3f", raw, o) for o in (0x70, 0x7c, 0x88))
            seats = self.seats_taken(pool, struct.unpack_from("<I", raw, CHILD)[0])
            if any(x != x or abs(x) > 1e5 for x in place) or 0 in seats and not every:
                continue
            why = "a wreck" if raw[WRECK[0]] & WRECK[1] else \
                    "closed to the player" if raw[CLOSED[0]] & CLOSED[1] else None
            if why and not every:
                barred.append((handle, kind, place, why))
            else:
                got.append(Vehicle(handle, kind, place, up[2], math.hypot(*speed), len(seats),
                                   math.atan2(ahead[1], ahead[0])))
        if not every:
            self.s["barred"] = barred
        return got

    def vehicle_kinds(self, types, every):
        """{an object's own type: the level's number for that kind of vehicle}."""
        tags = {kind: self.memory(types + kind * 0x28 + 4, 4) for kind in self.rides(every)}
        return {struct.unpack("<I", tag)[0]: kind for kind, tag in tags.items() if tag}

    def seats_taken(self, pool, child):
        """The seats of those who sit in a vehicle, from the first of the objects it carries on."""
        seats, n = [], 0
        while child & NONE < len(pool) and n < 16:
            _, _, sort, at = pool[child & NONE]
            raw = self.memory(at, 0x200) if at else None
            if raw is None:
                break
            if sort == UNIT:
                seats.append(struct.unpack_from("<h", raw, SEAT)[0])
            child, n = struct.unpack_from("<I", raw, NEXT)[0], n + 1
        return seats

    def rides(self, every=False):
        """The kinds of vehicle the unit drives in this level (its RIDES), by the level's own numbers; with
        every, each kind's radius."""
        level = levels.BY_NUMBER.get(self.level, level4)
        return level.RIDE_SIZE if every else level.RIDES

    def standing_by(self, reads, pos, own=None, within=4.5):
        """What stands round a place, for the log: the objects that no other one carries, nearest
        first, by sort and place."""
        got = []
        for handle, listed, sort, at in self.pool(reads):
            raw = self.memory(at, 0x100) if listed and at and sort in STANDING and handle != own else None
            if raw is None or struct.unpack_from("<I", raw, PARENT)[0] & NONE != NONE:
                continue
            place = struct.unpack_from("<3f", raw, PLACE)
            if all(x == x for x in place) and flat(place, pos) <= within and abs(place[2] - pos[2]) <= 4.0:
                got.append((flat(place, pos), sort, self.where(place)))
        return "; ".join("sort %d %s" % g[1:] for g in sorted(got)[:12]) or "nothing"

    def seated(self, reads):
        """What the unit sits in, as {handle, seat, place, forward, up, speed}, or None on foot."""
        handle, seat = reads.get(watches.RIDE), reads.get(watches.RIDE_SEAT)
        if not isinstance(handle, int) or not isinstance(seat, int) or handle & NONE == NONE or seat & 0xffff == 0xffff:
            return None
        got = [triple(reads.get(w)) for w in watches.RIDE_READS[2:]]
        if any(v is None or any(abs(x) > 1e5 for x in v) for v in got):
            return None
        return dict(zip(("place", "forward", "up", "speed"), got), handle=handle & 0xffffffff, seat=seat & 0xffff)
