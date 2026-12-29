"""Find vehicles, weapons on the ground and nearby objects in the game's object pool.
Start with Objects.pool to see how the driver reads the entries. Objects.make_of reads and
keeps weapon properties from the game's definitions."""
import collections
import math
import struct

from driver import levels, watches
from driver.geometry import flat
from driver.levels import level4
from driver.pace import TICKS_PER_SECOND
from driver.watches import (CHARGE_SPENT, DEFINITION_ENTRY_SIZE, DEFINITION_POINTER_OFFSET, LOADED, PARTS,
                            ROUNDS, triple)

# Each pool entry holds the handle's high half, flags, object type, four bytes the driver skips and the object pointer.
POOL_HEADER = struct.Struct("<HBBII")
VEHICLE_TYPE_SIZE, VEHICLE_TAG_OFFSET = 0x28, 4
VEHICLE_READ_BYTES = 0x138
MAX_CHILDREN, CHILD_READ_BYTES = 16, 0x200
STANDING_READ_BYTES = 0x100
FORWARD, UP, VELOCITY = 0x70, 0x7c, 0x88  # three vectors in the vehicle record
WORLD_LIMIT = 1e5          # largest plausible magnitude of a world coordinate
POSITION_SIZE = struct.calcsize("<3f")      # a position, direction or box extent
WORLD_MIDDLE = 0x30         # offset of the object's center in world coordinates, even when seated
INDEX_MASK = 0xffff         # a handle's low half selects a pool entry
NONE = INDEX_MASK           # all ones in that half means no object
UNIT, VEHICLE, WEAPON = 0, 1, 2             # sorts of an object
STANDING = (0, 1, 6, 7, 11)                 # units, vehicles, scenery, machines and crates
PLACE, PARENT, CHILD, NEXT, SEAT = 0x64, 0x14, 0x10, 0xc, 0x1fc             # fields of an object's record
WRECK, CLOSED = (0x10a, 4), (0x135, 0x10)   # a wreck, or closed to players (vehicle_seat_can_take_unit)
# Weapon definition fields (include/weapons/weapon_definition.h) in addition to those shared with watches.py.
# FLAGS locates the flags. PAIRS marks a weapon the player can hold alongside another.
# BEHAVIOR locates the trigger behavior and the barrel number that follows it.
# ONE_SHOT lists the behaviors the driver treats as firing once per pull.
# RECOVERY locates the barrel's recovery time in seconds.
FLAGS, PAIRS = 0x12c, 1 << 22
WEAPON_LISTS = struct.Struct("<iIiIiI")     # (count, pointer) for magazines, triggers and barrels at PARTS
BEHAVIOR, ONE_SHOT = 6, (1, 2, 4, 5)
BARREL_SIZE, RECOVERY, HEAT_A_SHOT = 0xec, 0x20, 0xa4
# The heat at which a weapon stops firing, in its definition. In its own record (include/weapons/weapons.h) the flags with the bit
# for one that has overheated and is not yet cool again, and its heat.
OVERHEATS_AT = 0x154
WEAPON_FLAGS, OVERHEATED, HEAT = 0x16c, 1 << 1, 0x180
RECOVERY_CAP = 60.0         # ticks of barrel recovery at most
ROUNDING_ALLOWANCE = 0.01   # tolerate a small fraction of a tick before rounding up
EXTRA_TICKS = 2             # wait this long after recovery before pulling again
PULL_LEAST = 6              # ticks from pull to pull of the trigger at the least

# (up: how much of its upward axis is up, 1 as it stands)
Vehicle = collections.namedtuple("Vehicle", "handle kind place up speed sitting heading")
# (fires: not a blade; charged: from a charge, not a magazine; pull: the ticks from one pull of the trigger to the next
# for a weapon that fires once a pull, else None; pairs: the other hand may hold a second one; overheats_at: the heat at
# which it stops firing, 0 for one that never does; shot_heat: the share of that which a shot adds)
Make = collections.namedtuple("Make", "fires charged pull pairs overheats_at shot_heat", defaults=(False, 0.0, 0.0))


def valid_place(place):
    """Return True if all coordinates are numbers within the world's expected range."""
    return place is not None and all(abs(x) <= WORLD_LIMIT for x in place)


def strictly_inside_world(place):
    """Return True for a place strictly inside the limits. Ground weapons and actor centers exclude the endpoints."""
    return place is not None and all(abs(x) < WORLD_LIMIT for x in place)


def has_parent(raw):
    """Return True if the parent handle's low half names another object in the pool."""
    parent, = struct.unpack_from("<I", raw, PARENT)
    return parent & INDEX_MASK != NONE


def ammunition_left(raw, make):
    """Return rounds or hundredths of a charge, or None for a blade or an unreadable definition."""
    if make is None or not make.fires:
        return None
    if make.charged:
        spent = struct.unpack_from("<f", raw, CHARGE_SPENT)[0]
        return int(100 * (1.0 - min(max(spent, 0.0), 1.0)) + 0.5)
    return sum(max(n, 0) for n in struct.unpack_from("<2h", raw, ROUNDS))


class Objects:
    """The pool, read at the moment it is asked for."""

    def pool(self, reads):
        """The pool's places as (handle, whether the object is active, sort, address);
        () while it is not read."""
        at = reads.get(watches.POOL)
        raw = self.memory(at, POOL_HEADER.size * watches.POOL_SIZE) if isinstance(at, int) else None
        if raw is None:
            return ()
        rows = (POOL_HEADER.unpack_from(raw, POOL_HEADER.size * i) for i in range(watches.POOL_SIZE))
        return [(salt << 16 | i, flags & 1, sort, address) for i, (salt, flags, sort, _, address) in enumerate(rows)]

    def record_address(self, reads, handle):
        """Return the record address stored at the pool index in the low half of the handle.
        Return None if the handle or pool address is unavailable or the entry cannot be read.
        The lookup does not check whether the high half of the handle still matches the entry."""
        pool = reads.get(watches.POOL)
        if not isinstance(handle, int) or not isinstance(pool, int):
            return None
        head = self.memory(pool + POOL_HEADER.size * (handle & INDEX_MASK), POOL_HEADER.size)
        return POOL_HEADER.unpack(head)[-1] if head else None

    def heat_of(self, reads, handle, make):
        """A weapon's heat as a share of that at which it stops firing: 1 as long as it is overheated, and 0 for one that
        never is or cannot be read."""
        address = self.record_address(reads, handle) if make and make.overheats_at > 0.0 else None
        raw = self.memory(address + WEAPON_FLAGS, HEAT + 4 - WEAPON_FLAGS) if address else None
        if raw is None:
            return 0.0
        heat, = struct.unpack_from("<f", raw, HEAT - WEAPON_FLAGS)
        return 1.0 if raw[0] & OVERHEATED else heat / make.overheats_at

    def vehicles(self, reads, every=False):
        """Return the level's vehicles that the unit could drive, as a list of Vehicle.
        These are of the kinds in the level's RIDES, with nobody in the driver's seat. Wrecks and vehicles closed to
        players are left out and kept in s["barred"] as (handle, kind, place, why).
        With every, return all vehicles of the kinds in RIDE_SIZE instead: driven, wrecked or closed ones too.
        A vehicle that another object carries is never returned."""
        pool, types = self.pool(reads), reads.get(watches.VEHICLE_TYPES)
        used = [sort for _, object_active, sort, _ in pool if object_active]
        self.s["pool_seen"] = len(used), used.count(VEHICLE)
        if not pool or not isinstance(types, int):
            return []
        kinds, got, barred = self.vehicle_kinds(types, every), [], []
        for handle, object_active, sort, at in pool:
            raw = self.memory(at, VEHICLE_READ_BYTES) if object_active and sort == VEHICLE and at else None
            if raw is None:
                continue
            tag = struct.unpack_from("<I", raw)[0]
            if tag not in kinds or has_parent(raw):
                continue
            kind, place = kinds[tag], struct.unpack_from("<3f", raw, PLACE)
            ahead, up, speed = (struct.unpack_from("<3f", raw, o) for o in (FORWARD, UP, VELOCITY))
            seats = self.seats_taken(pool, struct.unpack_from("<I", raw, CHILD)[0])
            if not valid_place(place) or 0 in seats and not every:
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

    def weapons_lying(self, reads):
        """The weapons that nobody carries, but for blades, as (place, what is left in it, its Make)."""
        got, table = [], reads.get(watches.DEFINITIONS)
        for _, object_active, sort, at in self.pool(reads) if isinstance(table, int) else ():
            raw = self.memory(at, ROUNDS + 4) if object_active and sort == WEAPON and at else None
            if raw is None or has_parent(raw):
                continue
            place = struct.unpack_from("<3f", raw, PLACE)
            make = self.make_of(struct.unpack_from("<I", raw)[0], table)
            left = ammunition_left(raw, make)
            if left is not None and strictly_inside_world(place):
                got.append((place, left, make))
        return got

    def left_in(self, raw, table):
        """Return the rounds left in the weapon or its remaining charge in hundredths.
        Return None for a blade or an unreadable weapon definition."""
        make = self.make_of(struct.unpack_from("<I", raw)[0], table)
        return ammunition_left(raw, make)

    def make_of(self, kind, table):
        """Return a Make from the game's weapon definition. Return None if the counts and pointers
        for the weapon part lists cannot be read so the next call can try again. Keep each Make for the rest of the level,
        even if some individual properties could not be read.
        After the driver reloads its files, replace results of the previous Make type because
        they may lack a field."""
        makes = self.s.setdefault("makes", {})
        if not isinstance(makes.get(kind), Make):
            entry = self.memory(table + DEFINITION_ENTRY_SIZE * (kind & INDEX_MASK) + DEFINITION_POINTER_OFFSET, 4)
            at = struct.unpack("<I", entry)[0] if entry else 0
            parts = self.memory(at + PARTS, WEAPON_LISTS.size) if at else None
            if parts is None:
                return None
            flags, raw = self.memory(at + FLAGS, 4), self.memory(at + OVERHEATS_AT, 4)
            overheats_at = struct.unpack("<f", raw)[0] if raw else 0.0
            magazines, first, triggers, trigger, barrels, barrel = WEAPON_LISTS.unpack(parts)
            fires = triggers > 0 and barrels > 0
            shot = self.memory(barrel + HEAT_A_SHOT, 4) if fires and overheats_at > 0.0 else None
            makes[kind] = Make(fires, magazines <= 0 or self.memory(first + LOADED, 2) == bytes(2),
                               self.pull_of(trigger, barrel, barrels) if fires else None,
                               bool(flags and struct.unpack("<I", flags)[0] & PAIRS),
                               overheats_at, struct.unpack("<f", shot)[0] / overheats_at if shot else 0.0)
        return makes[kind]

    def pull_of(self, trigger, barrel, barrels):
        """The ticks from one pull of this trigger to the next, for a weapon that fires once a pull; else None."""
        raw = self.memory(trigger + BEHAVIOR, 4)
        behavior, n = struct.unpack("<2h", raw) if raw else (0, 0)
        time = self.memory(barrel + BARREL_SIZE * n + RECOVERY, 4) if behavior in ONE_SHOT and 0 <= n < barrels else None
        if not time:
            return None
        seconds, = struct.unpack("<f", time)
        recovery_ticks = math.ceil(min(TICKS_PER_SECOND * seconds, RECOVERY_CAP) - ROUNDING_ALLOWANCE)
        return max(PULL_LEAST, recovery_ticks + EXTRA_TICKS)

    def vehicle_kinds(self, types, every):
        """{an object's own type: the level's number for that kind of vehicle}."""
        tags = {kind: self.memory(types + kind * VEHICLE_TYPE_SIZE + VEHICLE_TAG_OFFSET, 4)
                for kind in self.rides(every)}
        return {struct.unpack("<I", tag)[0]: kind for kind, tag in tags.items() if tag}

    def seats_taken(self, pool, child):
        """The seats of those who sit in a vehicle, from the first of the objects it carries on."""
        seats, n = [], 0
        while child & INDEX_MASK < len(pool) and n < MAX_CHILDREN:
            _, _, sort, at = pool[child & INDEX_MASK]
            raw = self.memory(at, CHILD_READ_BYTES) if at else None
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
        for handle, object_active, sort, at in self.pool(reads):
            if not object_active or not at or sort not in STANDING or handle == own:
                continue
            raw = self.memory(at, STANDING_READ_BYTES)
            if raw is None or has_parent(raw):
                continue
            place = struct.unpack_from("<3f", raw, PLACE)
            if any(math.isnan(x) for x in place):
                continue
            distance = flat(place, pos)
            if distance <= within and abs(place[2] - pos[2]) <= 4.0:
                got.append((distance, sort, self.where(place)))
        return "; ".join("sort %d %s" % g[1:] for g in sorted(got)[:12]) or "nothing"

    def seated(self, reads):
        """Return the vehicle's handle, seat, place, forward direction, up direction and velocity in a dictionary.
        The "speed" entry holds all three components of the velocity.
        Return None if the unit is on foot or the seat or vehicle readings are missing or invalid."""
        handle, seat = reads.get(watches.RIDE), reads.get(watches.RIDE_SEAT)
        if not isinstance(handle, int) or not isinstance(seat, int):
            return None
        if handle & INDEX_MASK == NONE or seat & INDEX_MASK == NONE:
            return None
        got = [triple(reads.get(w)) for w in watches.RIDE_READS[2:]]
        if not all(valid_place(v) for v in got):
            return None
        return dict(zip(("place", "forward", "up", "speed"), got), handle=handle & 0xffffffff, seat=seat & INDEX_MASK)
