"""port/play/second.py: the second player of a campaign for two on one copy, beside drive.py's first one.

It walks after the first player on the second gamepad, over the places that one has walked, comes right up to it where it
stands, goes with it into a volume that waits for both, and takes a seat beside it in a vehicle. It never shoots and takes no
weapon. So a run shows what the game does with a player who is only there: where a door or a lift waits for both, where the
level's scripts bring one along, and how one that has fallen comes back beside the other. drive.py calls look() at each sample
and puts the lines it gives into the run's script.
"""

import math
import struct

INDEX = "unit2=g_player_records->0x44->0x248"       # the second player's unit (a player's record is 0x21c bytes)
OBJECT = "g_object_headers->0x44->8+[unit2&0xffff]*12->"
PLACE, FACING = OBJECT + "0x64:float3", OBJECT + "0x18c:float3"
# what its unit sits in, the seat, and where that is (a seated unit's own place is one in its vehicle)
RIDE, SEAT, RIDE_PLACE = "ride2=" + OBJECT + "0x14", OBJECT + "0x1fc:2", "g_object_headers->0x44->8+[ride2&0xffff]*12->0x64:float3"
RIDE_ON = "g_object_headers->0x44->8+[ride2&0xffff]*12->0x14"     # a gun is a thing of its own, and sits on its vehicle
# what the game offers it to use where it stands and looks (player_find_interaction_target: the low half says what kind, the high one
# the seat; the second local player's record in g_player_control_globals, src/player_control_action_builder.cpp)
OFFER, OFFERED = "g_player_control_globals->0x114", (4, 5, 6)       # the kinds that are a seat in a vehicle
READS = [INDEX, PLACE, FACING, RIDE, SEAT, RIDE_PLACE, RIDE_ON, OFFER]

NEAR, STEP, REACHED = 2.5, 0.6, 0.7     # so near the first player it stands; the trail's places; so near one of them counts as there
LEVEL = 0.5                             # and no more over or under it: a ramp can turn back over its own foot
PUT = 6.0                               # a player that far from where the last look saw it was put there
CLOSE, WAITS = 0.9, 60                  # so near one that has stood for so many ticks: some doors and lifts wait until both are in a volume
HELD, HOP = 45, 60                      # ticks with no way made before a jump, and from one jump to the next
ASIDE, TURN = 120, 24                   # ticks with none before a step aside, and the ticks of the first one
SIDES = 6                               # so many of them, and the trail's next places are taken
ROOM = 1.6                              # and it gives a first one so much of it that feels for its way
INSET = 0.4                             # so far inside a volume that waits for both it stands
# a seat beside the first one: the sides of the vehicle it tries, in degrees from its front, from how far off it walks at its middle
# and how near it goes (a seat is taken from within 1.25 of its marker: vehicle_seat_accepts_approach; nearer, it climbs onto the
# hood), how far away it still tries, the ticks a walk may take, those the action button is held and answered in, and how far
# beside the middle it looks at each side, in degrees, with the ticks the game has to offer a seat there
CAR_SIDES, CAR_OFF, CAR_NEAR, CAR_FAR, CAR_WALK, CAR_HOLD = (-90, 90, 180, -45, 45, -135, 135), 2.4, 1.0, 30.0, 240, 60
CAR_LOOKS, CAR_WAIT = (0, 50, -50), 5


def triple(v):
    """A place or a direction read whole (link.py gives its twelve bytes), or None."""
    if isinstance(v, (bytes, bytearray)) and len(v) == 12:
        v = struct.unpack("<3f", v)
    return tuple(map(float, v)) if isinstance(v, (tuple, list)) and len(v) == 3 and all(map(math.isfinite, v)) else None


class Second:
    def __init__(self, send, log):
        self.send, self.log = send, log
        self.trail, self.last, self.first, self.own, self.stick = [], None, None, None, (0.0, 0.0)
        self.toward, self.moved, self.sides, self.held_on, self.aside, self.hopped = None, (0.0, 0), 0, None, (0, 0.0), -1000
        self.stands = None              # where the first player stands, and since which tick
        self.gone, self.falls, self.puts, self.far, self.told = None, 0, 0, 0.0, None
        self.sits, self.car, self.refused, self.out_at = None, None, [], -1000      # its own seat; the vehicle it goes to; those it got into by no side

    def push(self, x, y, more=()):
        """The stick, sent only when it changes: what the game holds stays until then."""
        if (x, y) != self.stick or more:
            self.stick = x, y
            self.send(["+0 pad 2 stick left %.2f %.2f" % (x, y)] + list(more))

    def comes(self, handle, first):
        """Whether it is on its way to a seat in the first one's vehicle."""
        return self.own is not None and (self.sits is None or handle not in (self.sits[0], self.sits[2])) and handle not in self.refused and math.dist(self.own, first) < CAR_FAR

    @staticmethod
    def steer(faces, dx, dy):
        """The stick that walks along (dx, dy): forward is along the view, right a quarter turn to its right. A tenth is fine enough,
        and spares the script a line a look."""
        n, m = math.hypot(dx, dy), math.hypot(faces[0], faces[1])
        if n < 1e-3 or m < 1e-3:
            return 0.0, 0.0
        fx, fy = faces[0] / m, faces[1] / m
        return round((dx * fy - dy * fx) / n, 1) + 0.0, round((dx * fx + dy * fy) / n, 1) + 0.0

    def board(self, seconds, tick, at, faces, car, turn, offer=0):
        """To the first one's vehicle and into a seat of it: at its middle from one side after the other until it is held there, the view
        turned at it and to both sides of it, and the action button held as soon as the game offers a seat."""
        c, place, ahead = self.car, car["place"], car["forward"]
        if c is None or c["handle"] != car["handle"] or c["since"] > tick + 60:
            c = self.car = {"handle": car["handle"], "sides": list(CAR_SIDES), "since": tick, "step": "to", "best": (1e9, tick), "turns": 0, "n": 0}
            self.log("%.1f s t%d: the second player goes to the first one's vehicle, %.1f away" % (seconds, tick, math.dist(at, place)))
        if not c["sides"]:
            self.log("%.1f s t%d: the second player found no seat in the first one's vehicle, from %d sides" % (seconds, tick, len(CAR_SIDES)))
            self.refused, self.car = self.refused + [c["handle"]], None
            self.push(0.0, 0.0)
            return
        if offer & 0xffff in OFFERED and c["step"] != "held":
            self.push(0.0, 0.0)
            self.send(["+0 pad 2 stick right 0 0", "+0 pad 2 press x-button 35t"])
            c.update(step="held", since=tick)
            self.log("t%d: the second player is offered seat %d and holds the action button, %.1f from the vehicle's middle" % (
                tick, offer >> 16 & 0xff, math.dist(at[:2], place[:2])))
            return
        head = math.degrees(math.atan2(ahead[1], ahead[0]))
        stands = math.degrees(math.atan2(at[1] - place[1], at[0] - place[0])) - head
        off_by = lambda side: (side - stands + 180.0) % 360.0 - 180.0
        if c["step"] == "to":
            # (the side nearest to where it stands next, and round the vehicle to it, not over it)
            c["sides"].sort(key=lambda side: abs(off_by(side)))
            by = off_by(c["sides"][0])
            way = math.radians(head + stands + max(-45.0, min(45.0, by)))
            dx, dy = place[0] + CAR_OFF * math.cos(way) - at[0], place[1] + CAR_OFF * math.sin(way) - at[1]
            if abs(by) < 15.0 and math.hypot(dx, dy) < REACHED or tick - c["since"] > CAR_WALK:
                c.update(step="at", since=tick, best=(1e9, tick))
            else:
                self.push(*self.steer(faces, dx, dy))
                return
        dx, dy = place[0] - at[0], place[1] - at[1]
        off = math.hypot(dx, dy)
        if c["step"] == "at":
            if off < c["best"][0] - 0.05:
                c["best"] = off, tick
            if off > CAR_NEAR and tick - c["best"][1] < 24 and tick - c["since"] < CAR_WALK:
                self.push(*self.steer(faces, dx, dy))
                return
            c.update(step="turn", since=tick, turns=0, n=0)
            self.push(0.0, 0.0)
            return
        if c["step"] == "turn" and tick >= c["since"]:
            side = (math.degrees(math.atan2(dy, dx) - math.atan2(faces[1], faces[0])) + CAR_LOOKS[c["n"]] + 180.0) % 360.0 - 180.0
            up = -15.0 - math.degrees(math.atan2(faces[2], math.hypot(faces[0], faces[1])))
            if turn is not None and (abs(side) > 12.0 or abs(up) > 25.0) and c["turns"] < 2:
                line, ticks = turn(side, up)
                self.send([line, "+%dt pad 2 stick right 0 0" % ticks])
                c.update(turns=c["turns"] + 1, since=tick + ticks + CAR_WAIT)
            elif c["n"] + 1 < len(CAR_LOOKS):
                c.update(n=c["n"] + 1, turns=0)
            else:
                c.update(step="to", since=tick, sides=c["sides"][1:])
        elif c["step"] == "held" and tick - c["since"] >= CAR_HOLD:
            c.update(step="to", since=tick, sides=c["sides"][1:])

    def look(self, seconds, tick, reads, first, plays=True, close=True, into=None, car=None, turn=None):
        """One look: the first player's place (None: it has no unit), whether anybody plays (no scene, no menu), and whether it may
        come right up to a first one that stands (not in the way of one that feels for its way step by step). into: the volume in which
        a script waits for both, once the first one stands there; car: what that one sits in (drive.py's seated); turn: drive.py's rule
        for the look stick, (degrees to the side, up) to a line and its ticks."""
        unit, at, faces = reads.get(INDEX), triple(reads.get(PLACE)), triple(reads.get(FACING))
        if tick is None or not isinstance(unit, int):
            return
        handle, seat, there = reads.get(RIDE), reads.get(SEAT), triple(reads.get(RIDE_PLACE))
        was, self.sits = self.sits, None
        if at is not None and unit & 0xffffffff != 0xffffffff and isinstance(handle, int) and isinstance(seat, int) and there and \
                handle & 0xffff != 0xffff and seat & 0xffff != 0xffff:
            under = reads.get(RIDE_ON)
            at, self.sits = there, (handle & 0xffffffff, seat & 0xffff, under & 0xffffffff if isinstance(under, int) else 0xffffffff)
        if self.sits != was:
            self.log("%.1f s t%d: the second player %s" % (seconds, tick, "is out of its seat" if self.sits is None else "sits in seat %d of %s" % (
                self.sits[1], "the first one's vehicle" if car and car["handle"] == self.sits[0] else "a gun on the first one's vehicle"
                if car and car["handle"] == self.sits[2] else "something else")))
            self.car = None
        back = self.told is not None and tick < self.told - 50
        if back:
            self.car, self.refused, self.out_at = None, [], -1000
            # (the level begins anew or was set back: the trail lies ahead of the players now, and whoever had fallen has a unit again)
            self.trail, self.last, self.first, self.own, self.gone, self.toward, self.aside, self.hopped = [], None, None, None, None, None, (0, 0.0), -1000
        self.told = tick
        if unit & 0xffffffff == 0xffffffff or at is None:
            if self.own is not None:
                self.gone, self.own, self.toward = tick, None, None
                self.falls += 1
                self.log("%.1f s t%d: the second player has no unit (%d so far)" % (seconds, tick, self.falls))
            self.push(0.0, 0.0)
            return
        if self.own is None:
            self.log("%.1f s t%d: the second player has a unit%s%s" % (
                seconds, tick, ", the level begun or set back" if back else "" if self.gone is None else ", %d ticks after it had none" % (tick - self.gone),
                "" if first is None else ", %.1f from the first" % math.dist(at, first)))
        elif math.dist(at, self.own) > PUT:
            self.puts += 1
            self.log("%.1f s t%d: the second player was put %.0f away%s" % (
                seconds, tick, math.dist(at, self.own), "" if first is None else ", %.1f from the first" % math.dist(at, first)))
            self.trail = [] if first is not None and math.dist(at, first) < PUT else self.trail
        self.own = at
        if first is None:
            self.push(0.0, 0.0)
            return
        if self.first is not None and math.dist(first, self.first) > PUT:
            self.trail, self.last = [], None    # (nobody walked between the two places)
        self.first = first
        if self.stands is None or tick < self.stands[1] or math.dist(first, self.stands[0]) > 1.0:
            self.stands = first, tick
        if car is not None and car.get("seats") == 1 and car["handle"] not in self.refused:
            self.refused, self.car = self.refused + [car["handle"]], None
            self.log("%.1f s t%d: the first one's vehicle has one seat for a player: the second goes on foot" % (seconds, tick))
        if self.sits is not None:
            # (it only rides along; left behind in it, it gets out)
            self.trail, self.last, self.toward = [], None, None
            self.far = max(self.far, math.dist(at, first))
            self.push(0.0, 0.0)
            if plays and (car is None or car["handle"] not in (self.sits[0], self.sits[2])) and not 0 <= tick - self.out_at < 90:
                self.out_at = tick
                self.send(["+0 pad 2 press x-button 35t"])
            return
        if self.last is None or math.dist(first, self.last) >= STEP:
            self.trail.append(first)
            self.last = first
        away = math.dist(at, first)
        self.far = max(self.far, away)
        came = [i for i, p in enumerate(self.trail) if math.dist(at[:2], p[:2]) < REACHED and abs(at[2] - p[2]) < LEVEL]
        if came:
            del self.trail[:came[-1] + 1]       # (come to is done with, however the unit is pushed about)
        if plays and faces is not None and car is not None and car["handle"] not in self.refused and away < (CAR_FAR if self.car else 6.0):
            self.board(seconds, tick, at, faces, car, turn, reads.get(OFFER) if isinstance(reads.get(OFFER), int) else 0)
            return
        inner = self.inside(into, at) if into is not None and away < 4.0 else None
        if plays and faces is not None and not close and away < ROOM and abs(at[2] - first[2]) < 1.0:
            # (out of its way, straight from it or to a side: with the second one at its back a first one stood in a corner for 500 ticks)
            way = math.atan2(at[1] - first[1], at[0] - first[0]) + math.radians((0, 60, -60, 120)[tick // 40 % 4])
            self.toward = None
            self.push(*self.steer(faces, math.cos(way), math.sin(way)))
            return
        if not plays or faces is None or away < (CLOSE if close and tick - self.stands[1] > WAITS else NEAR) and (inner is None or math.dist(inner[:2], at[:2]) < 0.15):
            self.toward = None
            self.push(0.0, 0.0)
            return
        ahead = inner if inner is not None and away < NEAR else self.trail[0] if self.trail else first
        dx, dy = ahead[0] - at[0], ahead[1] - at[1]
        n, (x, y) = math.hypot(dx, dy), self.steer(faces, dx, dy)
        if (x, y) == (0.0, 0.0):
            self.push(0.0, 0.0)
            return
        # (held: no nearer to that place for so long, whatever it did meanwhile; the steps aside are counted until it has come to the place it was held before)
        if ahead != self.toward or n < self.moved[0] - 0.3:
            self.toward, self.moved = ahead, (n, tick)
        if self.held_on != ahead:
            self.sides = 0
        held, more = tick - self.moved[1], []
        if held > (2 * TURN if self.sides else ASIDE) and tick >= self.aside[0] + 2 * TURN:
            here = next((i for i, p in enumerate(self.trail) if abs(p[2] - at[2]) < LEVEL), None) if self.sides >= 2 and abs(ahead[2] - at[2]) > 1.0 else None
            if here:
                # (fallen off beside a ramp, say, onto the floor it leads to: on where the trail comes to this height)
                del self.trail[:here]
            elif self.sides >= SIDES and len(self.trail) > 1:
                self.log("%.1f s t%d: the second player is held at (%.2f %.2f %.2f) before (%.2f %.2f %.2f): on to the trail's next places" % (
                    (seconds, tick) + at + tuple(ahead)))
                del self.trail[:min(3, len(self.trail) - 1)]
            else:
                # (to one side, on, to the other side for longer, on)
                self.held_on, self.sides = ahead, self.sides + 1
                self.aside = tick + TURN * ((self.sides + 1) // 2), 1.0 if self.sides % 2 else -1.0
        if tick < self.aside[0]:
            x, y = round(y * self.aside[1], 1) + 0.0, round(-x * self.aside[1], 1) + 0.0
        elif held > HELD and tick - self.hopped > HOP:
            self.hopped, more = tick, ["+0 pad 2 tap a-button"]
        self.push(x, y, more)

    @staticmethod
    def inside(b, at):
        """The place of a volume (drive.py's box) nearest to that one, INSET from its sides."""
        ways, corner, size = b[:2], b[3], b[4]
        p = list(at)
        for way, long in zip(ways, size):
            v = sum((at[i] - corner[i]) * way[i] for i in range(3))
            to = min(max(v, min(INSET, long / 2)), long - min(INSET, long / 2))
            p = [p[i] + (to - v) * way[i] for i in range(3)]
        return tuple(p)

    def words(self):
        """For the log's status line."""
        return "the second player: %s, %d falls, put %d times, %.0f away at the most" % (
            "no unit" if self.own is None else "%sat (%.2f %.2f %.2f)" % (("in seat %d " % self.sits[1] if self.sits else "",) + self.own),
            self.falls, self.puts, self.far)
