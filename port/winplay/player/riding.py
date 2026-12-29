"""Board a vehicle and fly the route in the way file's "board" and "fly" lines.

Start with board_step() on foot. The unit approaches an upright, intact, stationary vehicle
that has no driver and is open to the player. It first tries to board from behind.
Some scripts wait for a flight destination only after the unit boards. air_step() handles
boarding before such a request.

In the vehicle, fly_step() steers by pointing the view at the next waypoint and pushing the
move stick forward. The unit gets out near the last waypoint."""

import math
import struct

from winplay.geometry import angle_change, bearing, flat, frame_to_world, off_leg
from winplay.memory import OBJECT_UNIT_TYPES, UNIT_CENTER
from winplay.player.common import GAME_TICKS_PER_SECOND, OBJECT_PARENT, PLAYER_UNIT_HANDLE, USE_WAIT, VOLUME_COUNT_SPEC
from winplay.player.pushes import release_sticks

NOTES_KEPT = 40                 # the flights the report keeps
BOARD_MIN_UP = 0.5              # the vehicle's up vector must have a larger vertical component
BOARD_MAX_SPEED = 0.05          # board only below this speed
DRIVER_SEAT = 0
FLY_FROM = 9.0                  # a vehicle this near a place of the "board" line is one to take
FLY_REACH, FLY_MARK = 0.9, -0.34    # how far from the seat's marker to stand, and the marker's signed offset along the vehicle
FLY_SIDES = (180.0, 140.0, -140.0, 110.0, -110.0)   # from these sides in turn, in degrees round from its front
FLY_HOLD, FLY_TRIES = 12, 10    # reads per hold, converted to ticks on fast frames, and maximum boarding presses
                                # per vehicle for this flight
FLY_PRESS_EVERY = USE_WAIT / 2.0    # seconds between attempts to board or get out
FLY_WALKS, FLY_THERE = 40, 0.3  # the pushes to a seat, and how near its spot they bring the unit
FLY_DIRECT = 1.6                # approach the seat directly within this distance
FLY_ROUND, FLY_BESIDE, FLY_ASIDE = 1.0, 2.2, 50.0   # a vehicle this near the straight way is gone round, by a place so far
                                                    # beside it and so many degrees further round
FLY_NEAR, FLY_LAST = 6.0, 4.0   # a place of the way is reached this near in the air, and the last but one
FLY_TURN = 70.0                 # the unit flies ahead only when the yaw error is within this many degrees
FLY_MAX_CORRECTION = 60.0       # degrees per push on either axis
FLY_MIN_YAW, FLY_MIN_PITCH = 1.0, 2.0   # ignore smaller errors in degrees
FLY_PITCH_DISTANCE = 0.5        # minimum horizontal distance used to calculate pitch
# Seconds to wait after a turn and its input lag. Use a short estimate for unusually slow frames.
FLY_FRAME_LIMIT, FLY_FALLBACK_FRAME = 0.2, 0.05
FLY_MIN_DELAY = 1.0 / GAME_TICKS_PER_SECOND
FLY_MOVED = 0.5                 # distance that restarts the timer for a stalled vehicle
FLY_STILL, FLY_BACK = 2.0, 1.5  # one that has not moved for so many seconds goes back for so many
FLY_OUT = 2.0                   # it is got out of this near the way's end
FLY_EXIT_RADIUS_FACTOR = 1.5    # allow a wider horizontal approach when low enough
FLY_EXIT_HEIGHT = 1.1           # maximum height above the last waypoint for that approach
FLY_ASK = 6.0                   # seconds in a seat with nothing asked for until a flight of the way file's is begun
# Within this horizontal distance of the end, skip boarding if the start lies outside that radius.
# After getting out, count the flight as complete within this distance if the last waypoint is current.
# The unit continues on foot along the route in the way file.
FLY_AWAY = 20.0
FLY_TOLD = 2.0                  # seconds between two rows about a flight
FLY_FAR, FLY_MID = 20.0, 8.0    # at the last two places, full ahead this far off, then less, and less again
FLY_MID_STICK, FLY_NEAR_STICK = 0.6, 0.35    # forward stick settings as the vehicle slows down

# Object types, record layouts and links. doors.py, movers.py, pickups.py, sight.py and vitals.py use some of them too.
OBJECT_BIPED, OBJECT_VEHICLE = OBJECT_UNIT_TYPES
VECTOR3 = struct.Struct("<3f")
OBJECT_HANDLE = struct.Struct("<i")
SEAT_INDEX = struct.Struct("<h")
NEXT_CHILD, FIRST_CHILD = 0x0c, 0x10    # handles in the object record, followed by the parent handle
CHILD_LIMIT = 16                        # stop even if a chain loops
UNIT_SEAT, VEHICLE_READ_SIZE = 0x1fc, 0x138
VEHICLE_FACING, VEHICLE_UP, VEHICLE_VELOCITY = 0x70, 0x7c, 0x88
UNIT_DEAD_FLAG, VEHICLE_CLOSED = (0x10a, 4), (0x135, 0x10)   # flags: (the byte, its bit)


def unit_flag(raw, flag):
    """Return whether the specified bit is set in a unit record."""
    offset, bit = flag
    return bool(raw[offset] & bit)


def flight_correction(error, minimum):
    """Limit one axis of the turn in degrees, ignoring small or unreadable angles."""
    return max(-FLY_MAX_CORRECTION, min(FLY_MAX_CORRECTION, error)) if abs(error) >= minimum else 0.0


class Riding:
    """The vehicles boarded, and the flights in them."""

    def fresh(self):
        self.flight, self.flights = None, []        # in a vehicle; each flight's note
        self.boarding = None                        # the vehicle gone to
        self.seated = None                          # since when the unit has sat in one with nothing asked for
        Riding.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.flown = set()                          # the volumes flown to

    def fly_way(self, vol):
        """The "fly" line's places to volume VOL in the world, or None."""
        way = self.ways["flies"].get(vol) if self.ways and not self.ways_off and self.frame is not None else None
        return [frame_to_world(self.frame, q) for q in way] if way else None

    # ---- what is read

    def seat_now(self):
        """Return the vehicle address and seat number, or None on foot or if either is unreadable."""
        w = self.program()
        if w is None:
            return None
        me = w.object_address(self.watch_value(PLAYER_UNIT_HANDLE))
        raw = w.read_at(me + OBJECT_PARENT, OBJECT_HANDLE.size) if me else None
        parent = OBJECT_HANDLE.unpack(raw)[0] if raw else -1
        if parent == -1 or w.object_type(parent) != OBJECT_VEHICLE:
            return None
        seat, obj = w.read_at(me + UNIT_SEAT, SEAT_INDEX.size), w.object_address(parent)
        return {"address": obj, "seat": SEAT_INDEX.unpack(seat)[0]} if seat and obj else None

    def driven(self, child):
        """Whether one of the units in a vehicle, from the object CHILD on, sits in its first seat."""
        w = self.watcher
        for _ in range(CHILD_LIMIT):
            inner = w.object_address(child) if child != -1 else None
            if not inner:
                return False
            link = w.read_at(inner + NEXT_CHILD, OBJECT_HANDLE.size)
            seat = w.read_at(inner + UNIT_SEAT, SEAT_INDEX.size)
            if link is None:
                return False
            if w.object_type(child) == OBJECT_BIPED and seat is not None and SEAT_INDEX.unpack(seat)[0] == DRIVER_SEAT:
                return True
            child, = OBJECT_HANDLE.unpack(link)
        return False

    def free_vehicles(self, near):
        """The vehicles by one of the places NEAR that a player could take: [{"index", "at", "facing", "place" (which of
        NEAR), "off"}], those of the first place first."""
        got = []
        for index, _, obj in self.watcher.objects((OBJECT_VEHICLE,)):
            raw = self.watcher.read_at(obj, VEHICLE_READ_SIZE)
            if raw is None or len(raw) != VEHICLE_READ_SIZE:
                continue
            at, facing, up, velocity_vector = (VECTOR3.unpack_from(raw, o) for o in (
                UNIT_CENTER, VEHICLE_FACING, VEHICLE_UP, VEHICLE_VELOCITY))
            child, parent = struct.unpack_from("<2i", raw, FIRST_CHILD)
            if parent != -1 or up[2] <= BOARD_MIN_UP or math.hypot(*velocity_vector) >= BOARD_MAX_SPEED or \
                    unit_flag(raw, UNIT_DEAD_FLAG) or unit_flag(raw, VEHICLE_CLOSED) or \
                    any(x != x for x in at + facing):
                continue
            away, place = min((flat(at, q), k) for k, q in enumerate(near))
            if away <= FLY_FROM and not self.driven(child):
                got.append({"index": index, "at": list(at), "facing": math.degrees(math.atan2(facing[1], facing[0])),
                            "place": place, "off": away})
        return sorted(got, key=lambda v: (v["place"], v["off"]))

    # ---- into the seat

    def air_asked(self, u=None):
        """Return the volume of the first flight not flown yet that an "onward" line leads to, or None.
        The scripts may wait for such a volume only once the player sits in a vehicle, so nothing asks for it before.
        With U, the place of a unit on foot, a flight counts only if the unit is near the file's way to its volume. The
        volume before it must also have passed, or its onward way must have been tried again."""
        for vol, (to, _) in self.rules("onwards").items():
            if to in self.ways["flies"] and to not in self.flown and (u is None or (
                    vol in [v for _, v in self.passed] or to in self.onward_destinations_tried) and
                    self.way_near(to, self.watch_value(VOLUME_COUNT_SPEC), u) is not None):
                return to
        return None

    def air_step(self, view, pad, now, second, r):
        """Try to board for a flight before a script asks for it, while the unit has no wait or route to follow.
        Return True if retreating or boarding takes this step."""
        to = self.air_asked(r["unit center"]) if self.current_way is None and self.ways and self.ways["flies"] else None
        return to is not None and self.fight is None and (
            self.retreat_step(view, pad, now, second, r) or self.board_step(view, pad, now, second, r, to))

    def board_step(self, view, pad, now, second, r, vol=None):
        """Try to board a vehicle for the flight to VOL or, by default, the current target volume.
        Use the vehicle locations on the "board" line. Return True while approaching a seat, turning,
        pressing the action button or waiting between attempts. Return False if there is no flight
        to take or no eligible vehicle left to try."""
        vol = self.index if vol is None else vol
        way, u, push = self.fly_way(vol), r["unit center"], (view, pad, now, second, r)
        if not way or vol in self.flown or flat(u, way[-1]) <= FLY_AWAY < flat(way[0], way[-1]):
            return False
        b = self.boarding
        if b is None or b["volume"] != vol:
            b = self.boarding = {"volume": vol, "tries": {}, "last": None, "walks": 0, "told": None}
        if b["last"] is not None and second - b["last"] < FLY_PRESS_EVERY:
            return True
        free = [v for v in self.free_vehicles([frame_to_world(self.frame, q) for q in self.ways["boards"][vol]])
                if b["tries"].get(v["index"], 0) < FLY_TRIES]
        free_indices = [v["index"] for v in free]
        if free_indices != b["told"]:
            b["told"] = free_indices
            self._row(second, "vehicles that nobody drives by the flight's start: %s" % ("; ".join(
                "object %d at %s" % (v["index"], " ".join("%.1f" % x for x in self.frame_place(v["at"])))
                for v in free) or "none"), r)
        if not free:
            return False
        v = free[0]
        tries = b["tries"].get(v["index"], 0)
        mark, spot = self.seat_spot(v, FLY_SIDES[tries % len(FLY_SIDES)], u)
        if flat(u, spot) > FLY_THERE and b["walks"] < FLY_WALKS:
            b["walks"] += 1
            self.walk_to(*push, spot, "the level: to a vehicle's seat, {left} to it ({reads})")
            return True
        if self.turn_view(*push, mark, "at a vehicle", "its seat"):
            return True
        b["tries"][v["index"]], b["last"], b["walks"] = tries + 1, second, 0
        self._push(*push, "switch", [("press", ["x-button", "%dr" % FLY_HOLD])],
                   "the level: into a vehicle's seat, %.2f from its marker (the action button, %d reads, try %d)" % (
                       flat(u, mark), FLY_HOLD, tries + 1), notes=2)
        return True

    @staticmethod
    def seat_spot(v, side, u):
        """Return (the marker of vehicle V's seat, the place the unit at U should walk to).
        That place is FLY_REACH from the marker, SIDE degrees round from the vehicle's front. While the vehicle stands
        in the way there, it is a place beside the vehicle instead."""
        x, y = v["at"][:2]
        facing = math.radians(v["facing"])
        mark = [x + FLY_MARK * math.cos(facing), y + FLY_MARK * math.sin(facing), v["at"][2]]
        heading = facing + math.radians(side)
        spot = [mark[0] + FLY_REACH * math.cos(heading), mark[1] + FLY_REACH * math.sin(heading), u[2]]
        if off_leg(v["at"], u, spot) < FLY_ROUND and flat(u, spot) > FLY_DIRECT:
            turn = math.atan2(u[1] - y, u[0] - x)
            turn += math.copysign(math.radians(FLY_ASIDE), angle_change(math.degrees(turn), math.degrees(heading)))
            spot = [x + FLY_BESIDE * math.cos(turn), y + FLY_BESIDE * math.sin(turn), u[2]]
        return mark, spot

    # ---- in the air

    def fly_step(self, view, pad, now, second, r):
        """Handle the flight, including steering, backing up and getting out.
        Return True while the flight controls this step or waits for a position or view reading.
        A seated unit can still return False while it waits for a script to request a flight.
        With no enabled way file containing flights, return False without checking the seat.
        Once a flight begins, the unit tries to get out at the route's end. It also tries to get out when it has
        no route from the way file, when it does not sit in the driver's seat (0) or when the look rule cannot be read."""
        if not self.ways or self.ways_off or not self.ways["flies"]:
            return False
        seat = self.seat_now()
        if seat is None:
            self.seated = None
            if self.flight is not None:
                self.got_out(view, pad, now, second, r)
            return False
        raw = self.watcher.read_at(seat["address"] + UNIT_CENTER, VECTOR3.size)
        look, rule = self.look_now(), self.look_rule(second)
        if raw is None or look is None:
            return True
        at = list(VECTOR3.unpack(raw))
        if self.flight is None and not self.begin_flight(seat, at, second, r):
            return False
        self.gained(second)
        f = self.flight
        way, last = f["way"], len(f["way"]) - 1
        if math.dist(at, f["was"]) >= FLY_MOVED:
            f["was"], f["still"] = at, second
        while f["at"] < last and math.dist(at, way[f["at"]]) < (FLY_NEAR if f["at"] < last - 1 else FLY_LAST):
            f["at"] += 1
        to = way[f["at"]]
        over = f["at"] == last and (math.dist(at, to) < FLY_OUT or
                                    flat(at, to) < FLY_EXIT_RADIUS_FACTOR * FLY_OUT and at[2] < to[2] + FLY_EXIT_HEIGHT)
        if not f["whole"] or seat["seat"] != DRIVER_SEAT or rule is None or over:
            if second - f["out"] >= FLY_PRESS_EVERY:
                f["out"] = second
                self._row(second, "out of the vehicle, %.1f from the flight's end (the action button)" % math.dist(at, way[-1]),
                          None)
                self.stop_flight(view, pad, now, [("press", ["x-button", "%dr" % FLY_HOLD])])
            return True
        if second - f["still"] >= FLY_STILL and second >= f["back"] + FLY_STILL:
            f["back"], f["still"] = second + FLY_BACK, second + FLY_BACK
            self._row(second, "the vehicle stands: back for %.1f s" % FLY_BACK, None)
        if now >= f["till"]:
            self.fly_on(view, pad, now, second, at, look)
        return True

    def begin_flight(self, seat, at, second, r):
        """Set up the flight for a seated unit. Return True when the flight record is ready.
        Try the requested volume first, then the volume the unit boarded for. If neither is known,
        return False while waiting for a script request. Then try an "onward" destination, as when
        a reset puts the unit back in a seat. If no route applies, record the current position
        so fly_step() gets the unit out.
        A route whose ends are more than FLY_AWAY apart horizontally begins at its nearest place.
        Any other route begins at its first."""
        _, requested = self.target or (None, None)
        vol = requested
        way = self.fly_way(vol)
        if way is None and self.boarding is not None:
            vol = self.boarding["volume"]
        elif way is None and vol is None:
            if self.seated is None:
                self.seated = second
            if second - self.seated < FLY_ASK:
                return False
            vol = self.air_asked()
        if vol != requested:
            way = self.fly_way(vol)
        note = {"volume": vol, "from": round(second, 1), "to": None, "ended": None, "seat": seat["seat"]}
        if len(self.flights) < NOTES_KEPT:
            self.flights.append(note)
        begins = min(range(len(way)), key=lambda j: math.dist(at, way[j])) if way and flat(way[0], way[-1]) > FLY_AWAY else 0
        self.end_retreat("in a vehicle", second, r)
        self.end_fight("in a vehicle", second, r)
        self.end_way("in a vehicle", second, r)
        self.push = None
        #   volume, way, whole, at      where it leads, its places, whether they are the way file's, and the index of the next one
        #   was, still, back            the unit's place at the last read that it had moved at, when, and until when it goes back
        #   out, till, told             when the button to get out was held, until when the last turn lasts, and when the log was
        #                               last told
        self.flight = {"volume": vol, "way": way or [at], "at": begins, "note": note, "whole": bool(way), "was": at,
                       "still": second, "till": -1e9, "back": -1e9, "out": -1e9, "told": -1e9}
        self._row(second, "in a vehicle's seat %d: %s" % (seat["seat"], "a flight of %d places, from place %d" % (
            len(way), begins + 1) if way else "no flight is asked for, out of it"), None)
        return True

    @staticmethod
    def stop_flight(view, pad, now, more=()):
        """Drop earlier pending steps on this pad and let go of the sticks."""
        view._step(pad, now, [("drop", [])] + release_sticks() + list(more), "the level: out of the vehicle")

    def end_flight(self, why, second):
        """Record when and why an active flight ends, then clear both flight and boarding state.
        This also cancels boarding if the unit dies before the flight starts."""
        if self.flight is not None:
            self.flight["note"].update({"to": round(second, 1), "ended": why})
        self.flight, self.boarding = None, None

    def got_out(self, view, pad, now, second, r):
        """End the flight and prepare to continue on foot.
        Mark the destination as reached only if the last waypoint is current and the unit
        is within FLY_AWAY of it horizontally. Clear the walking track because the unit
        cannot retrace the flight on foot."""
        f, u = self.flight, r["unit center"]
        there = flat(u, f["way"][-1]) <= FLY_AWAY and f["at"] >= len(f["way"]) - 1
        if there:
            self.flown.add(f["volume"])
        self.stop_flight(view, pad, now)
        self._row(second, "out of the vehicle, %.1f from the flight's end" % flat(u, f["way"][-1]), r)
        self.end_flight("over its end" if there else "before its end", second)
        self.track = []                         # (no way back on foot over what was flown)
        self.end_search("the unit has flown", second)
        self.blocked = self.no_gain = 0
        if self.state == "walk":
            self.state = "scene"

    def fly_on(self, view, pad, now, second, at, look):
        """Steer from AT toward the next waypoint using the pitch and yaw in LOOK.
        The report gives the limited turn sent to the look rule. The full yaw error determines whether to fly forward."""
        f, (pitch, yaw) = self.flight, look
        last, to = len(f["way"]) - 1, f["way"][f["at"]]
        far = math.dist(at, to)
        side = angle_change(yaw, bearing(at, to))
        up = math.degrees(math.atan2(to[2] - at[2], max(flat(at, to), FLY_PITCH_DISTANCE))) - pitch
        if f["back"] > second:
            ahead = -1.0
        elif abs(side) > FLY_TURN:
            ahead = 0.0
        elif far > FLY_FAR or f["at"] < last - 1:
            ahead = 1.0
        else:
            ahead = FLY_MID_STICK if far > FLY_MID else FLY_NEAR_STICK
        turn_side = flight_correction(side, FLY_MIN_YAW)
        turn_up = flight_correction(up, FLY_MIN_PITCH)
        v, push_seconds = self.rule.push(turn_side, turn_up, self.least_push(view), self.look_held())
        a, b = self.look_stick(view, v)
        steps = [("drop", []), ("stick", ["left", "0", "%.2f" % ahead])]
        if a or b:
            steps += [("stick", ["right", "%.3f" % a, "%.3f" % b]), ("stick", ["right", "0", "0"], "+%.3f" % push_seconds)]
        else:
            push_seconds = 0.0
            steps.append(("stick", ["right", "0", "0"]))
        steps.append(("stick", ["left", "0", "0"], "+2"))       # (release 2 seconds after the turn unless replaced)
        view._step(pad, now, steps, "the level: in the air")
        frame = view.frame_time if view.frame_time < FLY_FRAME_LIMIT else FLY_FALLBACK_FRAME
        f["till"] = now + push_seconds + self.look_lag + max(frame, FLY_MIN_DELAY)
        if second - f["told"] >= FLY_TOLD:
            f["told"] = second
            self._row(second, "in the air at %s: %.1f to place %d of %d, "
                              "correction of %+.0f degrees yaw and %+.0f degrees pitch" % (
                " ".join("%.1f" % x for x in self.frame_place(at)), far, f["at"] + 1, last + 1, turn_side, turn_up), None)
