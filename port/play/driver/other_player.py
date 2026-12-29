"""Control the second, third or fourth player in a split-screen campaign.

Start with look(), which shared_campaign.py calls at each sample. It sends commands for the follower's
gamepad to the run's script. The follower walks the first player's trail, catches up when the first player
stops, enters volumes that require both players and tries to ride with the first player.

If the first player flies, fly() follows in a separate vehicle. Without a vehicle, stays_behind() keeps
the follower from walking over an edge. The follower never shoots or asks for a weapon. The game can
give it a weapon by touch. This lets a run
show what the game does with an extra player who takes no part in combat."""
import collections
import math

from driver.boarding import SEAT_PITCH
from driver.flying import OUT_AGAIN, reverse_if_stalled
from driver.geometry import DEEP, TO_THE_RIM, bearing, flat, half_turn, heading
from driver.levels.level4 import RESET_DROP
from driver.look import move_stick
from driver.watches import other_specs, triple

NAMES = {2: "second", 3: "third", 4: "fourth"}          # by the gamepad
# Interaction kinds that offer a vehicle seat
OFFERED = 4, 5, 6
NOBODY = 0xffffffff

# how near the first player it stands; how far apart the trail's places are at the least; how near one of them counts
# as reached
NEAR, STEP, REACHED = 2.5, 0.6, 0.7
LEVEL = 0.5                                 # and no more over or under it: a ramp can turn back over its own foot
PUT = 6.0                                   # a player that far from where the last look saw it was put there
# so near one that has stood for so many ticks: some doors and lifts wait until both players are in a volume
CLOSE, WAITS = 0.9, 60
ROOM = 1.6                                  # move away within this distance when the first player needs room
INSET = 0.4                                 # so far inside a volume that waits for both it stands
HELD, HOP = 45, 60                          # ticks with no way made before a jump, and from one jump to the next
# ticks with none before a step aside, those of the first one, and how many before it gives the place up
ASIDE, TURN, SIDES = 120, 24, 6
KEPT = 80                                   # so many of the places it has come by are kept
ALONE = 300                                 # ticks without a first player before it goes back over them

# a seat beside the first one: the sides of the vehicle it tries, in degrees from its front; how far off it walks round
# it, and how near its middle it goes (each seat sets its entry distance from its marker: vehicle_seat_accepts_approach;
# nearer, it climbs onto the hood)
CAR_SIDES, CAR_OFF, CAR_NEAR = (-90, 90, 180, -45, 45, -135, 135), 2.4, 1.0
# so near the first one it leaves the trail for a seat; how far off that one it still goes on with it, and how far off
# a vehicle of its own; ticks for the walk, and for the button and its answer
BESIDE_FIRST, CAR_FAR, OWN_FAR, CAR_WALK, CAR_HOLD = 6.0, 30.0, 12.0, 240, 60
OWN_APPROACH_TICKS, CAR_STUCK_TICKS = 60, 24
SEAT_BEHIND = 0.34          # distance from the middle of a flying vehicle back to its seat marker
SEAT_BESIDE = 0.9           # how far from that marker to stand on the chosen side
# degrees beside the middle that it looks at from each side, and the ticks the game has to offer a seat
CAR_LOOKS, CAR_WAIT = (0, 50, -50), 5
OWN_SIDES = (180, 140, -140, 110, -110)     # the sides of a flying vehicle of its own, from behind first
# in the air: so many of the trail's places ahead it looks, and so near the first one it waits
AIR_AHEAD, AIR_NEAR = 14, 8.0
FLIGHT_SEARCH_POINTS = 80   # Search this many points at the front of the trail for the nearest one.
# so near the first one, on foot by then, it gets out: any nearer its vehicle comes down on that one
LANDS_BESIDE = 4.5
AGAIN_NEAR = 15.0           # left behind on foot by a first one that flies, it walks again once that one is so near

ACTION = "press x-button 35t"

# what it sits in: the vehicle, the number of the seat there, and what that vehicle is mounted on
Seat = collections.namedtuple("Seat", "vehicle number on")


def offered_seat(offer):
    """Return the seat number in the third byte if the low two bytes offer a seat, otherwise None."""
    if isinstance(offer, int) and offer & 0xffff in OFFERED:
        return offer >> 16 & 0xff
    return None


class OtherPlayer:
    """Controls another player's gamepad to follow the first player on foot or in a vehicle.
    "own" and "first" give the follower's and first player's positions. "trail" holds the places still to follow
    and "past" the recent places passed or skipped. "back" marks the target that last prompted backtracking.
    "foot" marks the bottom of a deep drop ahead or below.

    "sits" records what the unit sits in, the seat and what that object sits on. "boarding" tracks the
    attempt to enter a vehicle. "alone" is since when the first player has no unit and "turned" whether
    it goes back since then. "refused" lists handles of vehicles it gives up on or that have only one
    player seat. "air" tracks its flight. "behind" says whether the first player flies off without it.

    "last_tick" is the tick of the last look with a tick and an integer unit reading.
    "toward" is the place the follower walks to, "nearest" its distance at the last progress and
    "nearest_at" the tick then. "hopped" is the tick of the last jump. "aside" is the side of a step
    aside, 1 to the right and -1 to the left, and "aside_until" the tick it ends. "gone" is the tick the follower lost
    its unit. "out_at" is the tick it last pressed the button to leave a seat outside fly().
    In fly(), "air" keeps that tick in "out". For the log, "falls" counts the
    units lost, "puts" how often the level put it elsewhere, and "far" is the most it was away from the first player."""

    def __init__(self, send, log, pad):
        self.send_lines, self.log, self.pad, self.name, self.specs = send, log, pad, NAMES[pad], other_specs(pad)
        # its move stick; where the first player stands, and since which tick
        self.stick, self.stands, self.stands_since = (0.0, 0.0), None, 0
        self.last_tick, self.falls, self.puts, self.far = None, 0, 0, 0.0
        self.sits, self.sides, self.held_on = None, 0, None     # (sides: the steps aside made at the place held_on)
        self.forget()

    def forget(self):
        """Clear the trail, the places and whatever the follower was doing.
        This is for the start and for a level that begins again: whoever had fallen has a unit again, and nobody has
        walked anywhere."""
        self.trail, self.last, self.first, self.own, self.gone = [], None, None, None, None
        self.past, self.back, self.foot, self.alone, self.turned = [], None, None, None, False
        self.toward, self.nearest, self.nearest_at, self.hopped = None, 0.0, 0, -1000
        self.aside_until, self.aside = 0, 0.0
        self.boarding, self.refused, self.out_at, self.air, self.behind = None, [], -1000, None, False

    # ---- its lines

    def send(self, *steps):
        """Steps of its gamepad into the run's script."""
        self.send_lines(["+0 pad %d %s" % (self.pad, step) for step in steps])

    def turn_view(self, turn, side, up):
        """A push of its look stick by the rule `turn` (shared_campaign.py, stick_of_other), so many degrees to the side
        and up; the ticks it lasts."""
        stick, ticks = turn(side, up)
        self.send_lines(["+0 pad %d stick right %.3f %.3f" % (self.pad, *stick),
                         "+%dt pad %d stick right 0 0" % (ticks, self.pad)])
        return ticks

    def tell(self, seconds, tick, what):
        self.log("%.1f s t%d: the %s player %s" % (seconds, tick, self.name, what))

    # ---- a look

    def look(self, seconds, tick, reads, first, plays=True, close=True, into=None, car=None, turn=None, flight=None):
        """Read the follower's state and decide what to send to its gamepad at this sample.
        first is the first player's position, or None if that player has no unit. plays is true outside scenes
        and menus. close allows the follower to come right up to the first player when that player stands still.
        into is the volume where a script waits for both players. car is the first player's vehicle or one
        for the follower. turn takes angles in degrees to the side and up and returns the stick position and
        how many ticks to hold it. flight is "on" while the first player flies and "over" for a while afterward."""
        unit, at, faces = reads.get(self.specs.index), triple(reads.get(self.specs.place)), \
                triple(reads.get(self.specs.facing))
        if tick is None or not isinstance(unit, int):
            return
        at = self.read_seat(seconds, tick, reads, at if unit & NOBODY != NOBODY else None, car)
        back = self.last_tick is not None and tick < self.last_tick - RESET_DROP
        if back:
            self.forget()
        self.last_tick = tick
        if not self.place_told(seconds, tick, at, first, back):
            self.push(0.0, 0.0)
            return
        if first is None:
            self.go_back(seconds, tick, at, faces, plays)
            return
        if self.alone is not None:
            self.trail, self.past, self.last = [], [], None         # (it comes back beside this one)
            self.alone, self.turned = None, False
        self.follow_first(tick, first)
        if car and car.get("seats") == 1 and car["handle"] not in self.refused:
            self.refused, self.boarding = self.refused + [car["handle"]], None
            self.tell(seconds, tick, "goes on foot: the first one's vehicle has one seat for a player")
        self.far = max(self.far, math.dist(at, first))
        if self.sits is not None:
            self.ride_along(seconds, tick, at, faces, first, plays, car, turn, flight)
            return
        self.air = None
        self.note_trail(first)
        self.come_to(at)
        if not plays or faces is None:
            self.stop()
        elif car and self.goes_for(car, at, first, flight):
            self.board(seconds, tick, at, faces, car, turn, reads.get(self.specs.offer))
        elif self.stays_behind(seconds, tick, at, first, flight):
            self.stop()
        else:
            self.walk(seconds, tick, at, faces, first, close, into)

    def read_seat(self, seconds, tick, reads, at, car):
        """What it sits in, in self.sits. Its place: the vehicle's while it does."""
        w, was = self.specs, self.sits
        handle, seat, there, under = reads.get(w.ride), reads.get(w.seat), triple(reads.get(w.ride_place)), \
                reads.get(w.ride_on)
        self.sits = None
        if at is not None and isinstance(handle, int) and isinstance(seat, int) and there and \
                handle & 0xffff != 0xffff and seat & 0xffff != 0xffff:
            at, self.sits = there, Seat(handle & NOBODY, seat & 0xffff, under & NOBODY if isinstance(under, int) else NOBODY)
        if self.sits != was:
            self.tell(seconds, tick, "is out of its seat" if self.sits is None else "sits in seat %d of %s" % (
                self.sits.number, self.sits_in(car)))
            self.boarding = None
        return at

    def sits_in(self, car):
        """What it sits in, for the log. car: as in look."""
        vehicle, seat, on = self.sits
        if car and not car.get("own") and car["handle"] in (vehicle, on):
            return "the first one's vehicle" if car["handle"] == vehicle else "a gun on the first one's vehicle"
        return "a vehicle of its own" if seat == 0 else "something else"

    def place_told(self, seconds, tick, at, first, back):
        """Its place taken, and to the log when it has lost its unit, has one again, or was put elsewhere by the
        level. False without a unit."""
        far = "" if first is None or at is None else ", %.1f from the first" % math.dist(at, first)
        if at is None:
            if self.own is not None:
                self.gone, self.own, self.toward, self.falls = tick, None, None, self.falls + 1
                self.tell(seconds, tick, "has no unit (%d so far)" % self.falls)
            return False
        if self.own is None:
            self.tell(seconds, tick, "has a unit%s%s" % (
                ", the level begun or set back" if back else "" if self.gone is None
                else ", %d ticks after it had none" % (tick - self.gone), far))
        elif math.dist(at, self.own) > PUT:
            self.puts += 1
            self.tell(seconds, tick, "was put %.0f away%s" % (math.dist(at, self.own), far))
            self.past = []                      # (it did not walk here)
            if first is not None and math.dist(at, first) < PUT:
                self.trail = []
        self.own = at
        return True

    def follow_first(self, tick, first):
        """Where the first player is, and since when it stands there."""
        if self.first is not None and math.dist(first, self.first) > PUT:
            self.trail, self.last = [], None                                # (nobody walked between the two places)
        self.first = first
        if self.stands is None or tick < self.stands_since or math.dist(first, self.stands) > 1.0:
            self.stands, self.stands_since = first, tick

    def note_trail(self, first):
        if self.last is None or math.dist(first, self.last) >= STEP:
            self.trail.append(first)
            self.last = first

    def come_to(self, at):
        """Find the last place of the trail that the follower, who stands at AT, has reached: less than REACHED away on the
        floor and less than LEVEL higher or lower. That place and all before it go from the trail to the past, the way that
        go_back walks."""
        came = [i for i, p in enumerate(self.trail) if flat(at, p) < REACHED and abs(at[2] - p[2]) < LEVEL]
        if came:
            self.come_by(came[-1] + 1)

    def come_by(self, n):
        """Move the first n points of the trail to the follower's recent history."""
        self.past = (self.past + self.trail[:n])[-KEPT:]
        del self.trail[:n]

    def goes_for(self, car, at, first, flight):
        """Return True when the follower should leave the trail to board this vehicle.
        Check both the distance to the first player and the estimated length of the remaining trail.
        A wall can separate players who appear close. Allow a longer approach once boarding starts.
        For a vehicle of its own, the follower must stay within OWN_FAR of it. Once the first player
        flies, the follower can approach that vehicle regardless of the distance to the first player."""
        if car["handle"] in self.refused or "place" not in car:
            return False                    # (it has just got out of the one without a place)
        begun, off = self.boarding is not None, max(math.dist(at, first), STEP * len(self.trail))
        if car.get("own"):
            return math.dist(at, car["place"]) < OWN_FAR and (off < BESIDE_FIRST or begun or flight == "on")
        return off < (CAR_FAR if begun else BESIDE_FIRST)

    def stays_behind(self, seconds, tick, at, first, flight):
        """Whether the first one has flown off and it has no vehicle: the way after it leads over an edge, so it stands
        until the first is near it again and flight is no longer "on", wherever the level may have put it by then.
        Vehicles that it found no
        seat in are tried again after that."""
        if flight == "on" and not self.behind:
            self.behind = True
            self.tell(seconds, tick, "stays behind: the first one flies, %.0f away" % math.dist(at, first))
        elif self.behind and flight != "on" and math.dist(at, first) < AGAIN_NEAR:
            self.behind, self.trail, self.last, self.refused = False, [], None, []
        return self.behind

    def go_back(self, seconds, tick, at, faces, plays):
        """Wait ALONE ticks after the first player loses its unit, then retrace the follower's route.
        The game brings the first player back beside the follower. An enemy threatening
        the follower can prevent this (ai_is_respawn_blocked), so the follower walks back."""
        if self.alone is None:
            self.alone = tick
        waited = tick - self.alone
        if waited >= ALONE and not self.turned:
            self.turned, self.trail, self.past = True, self.past[::-1], []
            self.tell(seconds, tick, "goes back over %d places: the first one has had no unit for %d ticks" % (
                len(self.trail), waited))
        self.come_to(at)
        if self.turned and self.trail and plays and faces is not None and self.sits is None:
            self.walk(seconds, tick, at, faces, self.trail[-1], True, None)
        else:
            self.stop()

    # ---- the sticks

    def push(self, x, y, more=()):
        """The move stick, sent when it changes or with more steps: what the game holds stays until then."""
        if (x, y) != self.stick or more:
            self.stick = x, y
            self.send("stick left %.2f %.2f" % move_stick(x, y), *more)

    def stop(self):
        self.toward = None
        self.push(0.0, 0.0)

    @staticmethod
    def steer(faces, dx, dy):
        """The stick that walks along (dx, dy): forward is along the view, right a quarter turn to its right. A tenth is
        fine enough, and spares the script a line a look."""
        n, m = math.hypot(dx, dy), math.hypot(faces[0], faces[1])
        if n < 1e-3 or m < 1e-3:
            return 0.0, 0.0
        fx, fy = faces[0] / m, faces[1] / m
        return round((dx * fy - dy * fx) / n, 1) + 0.0, round((dx * fx + dy * fy) / n, 1) + 0.0

    @staticmethod
    def pitch(faces):
        return math.degrees(math.atan2(faces[2], math.hypot(faces[0], faces[1])))

    # ---- on foot

    def walk(self, seconds, tick, at, faces, first, close, into):
        """Walk after the first player over the trail's places.
        If close is False the first player needs room. A follower within ROOM tries different directions
        to make room if the height difference is less than 1.0.
        With into, a follower within NEAR of the first player goes to a place inside that volume."""
        away = math.dist(at, first)
        if not close and away < ROOM and abs(at[2] - first[2]) < 1.0:
            # (straight from it, or to a side by turns)
            way = heading(first, at) + math.radians((0, 60, -60, 120)[tick // 40 % 4])
            self.toward = None
            self.push(*self.steer(faces, math.cos(way), math.sin(way)))
            return
        inner = self.inside(into, at) if into is not None and away < 4.0 else None
        if away < (CLOSE if close and tick - self.stands_since > WAITS else NEAR) and \
                (inner is None or flat(inner, at) < 0.15):
            self.stop()
            return
        to = inner if inner is not None and away < NEAR else self.trail[0] if self.trail else first
        off, (x, y) = flat(at, to), self.steer(faces, to[0] - at[0], to[1] - at[1])
        if (x, y) == (0.0, 0.0):
            if off < 1e-3 and to in self.trail[:1]:
                self.come_by(1)             # (the first one jumped here, and no step leads to a place right overhead)
            self.push(0.0, 0.0)
            return
        if to != self.toward or off < self.nearest - 0.3:
            self.toward, self.nearest, self.nearest_at = to, off, tick
        if self.held_on != to:
            self.sides = 0
        held, more = tick - self.nearest_at, []
        if held > (2 * TURN if self.sides else ASIDE) and tick >= self.aside_until + 2 * TURN:
            self.held_at(seconds, tick, at, to)
        if tick < self.aside_until:
            x, y = round(y * self.aside, 1) + 0.0, round(-x * self.aside, 1) + 0.0
        elif held > HELD and tick - self.hopped > HOP:
            self.hopped, more = tick, ["tap a-button"]
        if self.goes_deep(at):
            x, y = 0.5 * x, 0.5 * y
        self.push(x, y, more)

    def goes_deep(self, at):
        """Whether it is at the rim of a deep drop of the trail, or in the air over its foot."""
        near = [p for p in self.trail[:6] if flat(p, at) < TO_THE_RIM + STEP and at[2] - p[2] > DEEP]
        if near:
            self.foot = near[-1]
        elif self.foot and at[2] - self.foot[2] < LEVEL:
            self.foot = None
        return self.foot is not None

    def held_at(self, seconds, tick, at, to):
        """Try to get past a point on the trail that the follower cannot reach.
        Alternate steps to either side, making each pair longer. After two steps, if the target is far above
        or below the follower, look ahead for a point at the follower's height. A fall beside a ramp can
        land the follower on the floor the ramp leads to.
        After SIDES steps, go back to the nearest past point at the same height and try again. If there is
        no such point or the last attempt to go back was for this target, skip ahead if the trail continues."""
        here = next((i for i, p in enumerate(self.trail) if abs(p[2] - at[2]) < LEVEL), None) if self.sides >= 2 and \
                abs(to[2] - at[2]) > 1.0 else None
        behind = [(math.dist(p, at), i) for i, p in enumerate(self.past) if abs(p[2] - at[2]) < LEVEL]
        if here:
            self.come_by(here)
        elif self.sides >= SIDES and behind and self.back != to:
            i = min(behind)[1]
            self.trail, self.past, self.back = self.past[i:] + self.trail, self.past[:i], to
            self.tell(seconds, tick, "is held at (%.2f %.2f %.2f) before (%.2f %.2f %.2f): back to (%.2f %.2f %.2f), "
                      "where it came by" % (*at, *to, *self.trail[0]))
        elif self.sides >= SIDES and len(self.trail) > 1:
            self.tell(seconds, tick, "is held at (%.2f %.2f %.2f) before (%.2f %.2f %.2f): on to the trail's next "
                      "places" % (*at, *to))
            self.come_by(min(3, len(self.trail) - 1))
        else:
            self.held_on, self.sides = to, self.sides + 1
            self.aside_until, self.aside = tick + TURN * ((self.sides + 1) // 2), 1.0 if self.sides % 2 else -1.0

    @staticmethod
    def inside(b, at):
        """The nearest place between the sides of a volume's box, INSET from them, at the same height in the box."""
        p = list(at)
        for way, long in zip((b.forward, b.left), b.extent):
            v = sum((at[i] - b.corner[i]) * way[i] for i in range(3))
            to = min(max(v, min(INSET, long / 2)), long - min(INSET, long / 2))
            p = [p[i] + (to - v) * way[i] for i in range(3)]
        return tuple(p)

    # ---- into a seat

    def comes(self, handle, first):
        """Whether the first player should wait for it to take a seat in the vehicle."""
        return self.own is not None and handle not in self.refused and \
                (self.sits is None or handle not in (self.sits.vehicle, self.sits.on)) and \
            math.dist(self.own, first) < CAR_FAR

    def board(self, seconds, tick, at, faces, car, turn, offer=0):
        """Try to board the vehicle from each available side.
        In "to", walk around the vehicle to the chosen side. In "at", approach the seat.
        In "turn", look at the vehicle and then to either side.
        As soon as the game offers a seat, hold the action button and wait in "held" for the result.

        car is the vehicle passed to look. In self.boarding, "sides" lists the sides still to try,
        "step" is one of the four above and "since" the tick it began, or in "turn" the tick of the next look.
        "best" is the nearest approach and its tick. "look_index" is the place in CAR_LOOKS and "turns" the pushes of
        the view made for it."""
        boarding = self.boarding
        whose = "its own" if car.get("own") else "the first one's"
        sides = OWN_SIDES if car.get("own") else CAR_SIDES
        if boarding is None or boarding["handle"] != car["handle"] or boarding["since"] > tick + 60:
            boarding = self.boarding = {"handle": car["handle"], "sides": list(sides),
                                        "since": tick, "step": "to", "best": (1e9, tick), "turns": 0, "look_index": 0}
            self.tell(seconds, tick, "goes to %s vehicle, %.1f away" % (whose, math.dist(at, car["place"])))
        seat = offered_seat(offer)
        if not boarding["sides"]:
            self.tell(seconds, tick, "found no seat in %s vehicle, from %d sides" % (whose, len(sides)))
            self.refused, self.boarding = self.refused + [boarding["handle"]], None
            self.push(0.0, 0.0)
        elif seat is not None and boarding["step"] != "held":
            self.push(0.0, 0.0)
            self.send("stick right 0 0", ACTION)
            boarding.update(step="held", since=tick)
            self.tell(seconds, tick, "is offered seat %d and holds the action button, %.1f from the middle of it" % (
                seat, flat(at, car["place"])))
        elif boarding["step"] in ("to", "at"):
            walk = self.round_car(tick, at, boarding, car) if boarding["step"] == "to" else None
            walk = walk or self.up_to_car(tick, at, boarding, car)
            if walk:
                self.push(*self.steer(faces, *walk), self.hop_free(tick, at, boarding))
            else:
                self.push(0.0, 0.0)
        elif boarding["step"] == "turn":
            if tick >= boarding["since"]:
                self.look_for_seat(tick, at, faces, boarding, car["place"], turn)
        elif tick - boarding["since"] >= CAR_HOLD:
            self.next_side(tick, boarding)

    def hop_free(self, tick, at, boarding):
        """A jump on the way round a vehicle where something has held it for a while: loose things stand about there."""
        was_at, since = boarding.get("was") or (at, tick)
        if math.dist(at, was_at) > 0.3 or "was" not in boarding:
            was_at, since = boarding["was"] = at, tick
        if tick - since <= HELD or tick - self.hopped <= HOP:
            return ()
        self.hopped = tick
        return ("tap a-button",)

    @staticmethod
    def next_side(tick, boarding):
        boarding.update(step="to", since=tick, sides=boarding["sides"][1:])

    @staticmethod
    def round_car(tick, at, boarding, car):
        """The way round the vehicle to its next side, not over it: the nearest of those left, but for one of its own,
        whose sides have an order. None once it is there, or has walked long enough."""
        place, head = car["place"], bearing((0.0, 0.0), car["forward"])
        stands = bearing(place, at) - head
        if not car.get("own"):
            boarding["sides"].sort(key=lambda side: abs(half_turn(side - stands)))
        by = half_turn(boarding["sides"][0] - stands)
        way = math.radians(head + stands + max(-45.0, min(45.0, by)))
        dx, dy = place[0] + CAR_OFF * math.cos(way) - at[0], place[1] + CAR_OFF * math.sin(way) - at[1]
        if abs(by) < 15.0 and math.hypot(dx, dy) < REACHED or tick - boarding["since"] > CAR_WALK:
            boarding.update(step="at", since=tick, best=(1e9, tick))
            return None
        return dx, dy

    @staticmethod
    def up_to_car(tick, at, boarding, car):
        """Return (dx, dy) for the approach from the chosen side of the vehicle.
        Aim for the middle of the first player's vehicle. For the follower's own vehicle, aim beside the seat,
        0.34 behind the middle. Standing on the vehicle can put the player outside the seat's approach angle.
        Return None and start looking for a seat when the approach ends or time runs out."""
        place, ahead = car["place"], car["forward"]
        dx, dy = place[0] - at[0], place[1] - at[1]
        off = math.hypot(dx, dy)
        if car.get("own"):
            way = math.radians(bearing((0.0, 0.0), ahead) + boarding["sides"][0])
            length = math.hypot(ahead[0], ahead[1]) or 1.0
            dx, dy = dx - SEAT_BEHIND * ahead[0] / length + SEAT_BESIDE * math.cos(way), \
                    dy - SEAT_BEHIND * ahead[1] / length + SEAT_BESIDE * math.sin(way)
            goes_on = math.hypot(dx, dy) > 0.25 and tick - boarding["since"] < OWN_APPROACH_TICKS
        else:
            nearest, since = boarding["best"]
            if off < nearest - 0.05:
                nearest, since = boarding["best"] = off, tick
            goes_on = off > CAR_NEAR and tick - since < CAR_STUCK_TICKS and tick - boarding["since"] < CAR_WALK
        if goes_on:
            return dx, dy
        boarding.update(step="turn", since=tick, turns=0, look_index=0)
        return None

    def look_for_seat(self, tick, at, faces, boarding, place, turn):
        """The view at the vehicle's middle, then beside it, up to two pushes for each; then the next side."""
        look_index = boarding["look_index"]
        side = half_turn(bearing(at, place) - bearing((0.0, 0.0), faces) + CAR_LOOKS[look_index])
        up = SEAT_PITCH - self.pitch(faces)
        if turn is not None and (abs(side) > 12.0 or abs(up) > 25.0) and boarding["turns"] < 2:
            boarding.update(turns=boarding["turns"] + 1, since=tick + self.turn_view(turn, side, up) + CAR_WAIT)
        elif look_index + 1 < len(CAR_LOOKS):
            boarding.update(look_index=look_index + 1, turns=0)
        else:
            self.next_side(tick, boarding)

    # ---- in one

    def ride_along(self, seconds, tick, at, faces, first, plays, car, turn, flight):
        """Ride with the first player, fly a separate vehicle or try to get out.
        A seat in the first player's vehicle or a gun mounted on it counts as riding along.
        During flight and landing, fly a separate vehicle from its pilot's seat.
        Otherwise, try to get out during play if the first player no longer shares the ride."""
        with_first = car is not None and car["handle"] in (self.sits.vehicle, self.sits.on)
        if plays and flight and faces is not None and self.sits.number == 0 and \
                (car is None or car.get("own") or car["handle"] != self.sits.vehicle):
            self.fly(seconds, tick, at, faces, first, turn, flight == "over")
            return
        self.trail, self.last, self.air = [], None, None
        self.stop()
        if plays and not with_first and not 0 <= tick - self.out_at < 90:
            self.out_at = tick
            self.send(ACTION)

    def fly(self, seconds, tick, at, faces, first, turn, over):
        """In a flying vehicle of its own: after the first player over the places that one has flown, the view on them
        and the move stick ahead. Once that one is out of its vehicle, down beside it and out as well."""
        if self.air is None or self.air["t"] > tick:
            self.air = {"t": tick, "until": tick, "out": -1000, "last": at, "slow": 0, "back": -1}
            self.trail, self.last = [], None
            self.tell(seconds, tick, "flies after the first, %.0f away" % math.dist(at, first))
        a, trail = self.air, self.trail
        ticks, moved = tick - a["t"], math.dist(at, a["last"])
        a["t"], a["last"] = tick, at
        self.note_trail(first)
        candidates = range(min(len(trail), FLIGHT_SEARCH_POINTS))
        nearest = min(candidates, key=lambda k: math.dist(at, trail[k]), default=0)
        del trail[:nearest]
        off = flat(at, first)
        lands = over and off < 14.0
        if lands and off < LANDS_BESIDE and at[2] - first[2] < 2.5:
            self.push(0.0, 0.0)
            if tick - a["out"] >= OUT_AGAIN:
                a["out"] = tick
                self.send("stick right 0 0", ACTION)
                self.tell(seconds, tick, "gets out of its vehicle, %.1f from the first" % math.dist(at, first))
            return
        to = trail[min(AIR_AHEAD, len(trail) - 1)] if trail and not lands else first
        side = half_turn(bearing(at, to) - bearing((0.0, 0.0), faces))
        up = math.degrees(math.atan2(to[2] - at[2], max(flat(to, at), 0.5))) - self.pitch(faces)
        if turn is not None and tick >= a["until"] and max(abs(side), abs(up)) > 4.0:
            a["until"] = tick + 2 + self.turn_view(turn, max(-60.0, min(60.0, side)), max(-40.0, min(40.0, up)))
        ahead = 0.0 if abs(side) > 70.0 or not over and math.dist(at, first) < AIR_NEAR else 0.5 if over and \
                off < 10.0 else 1.0
        reverse_if_stalled(a, tick, ticks, moved, ahead)
        self.push(0.0, -1.0 if a["back"] > tick else ahead)

    def words(self):
        """For the log's status line."""
        return "the %s player: %s, %d falls, put %d times, %.0f away at the most" % (
            self.name, "no unit" if self.own is None else "%sat (%.2f %.2f %.2f)" % (
                    ("in seat %d " % self.sits.number if self.sits else "",) + self.own),
            self.falls, self.puts, self.far)
