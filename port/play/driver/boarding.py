"""Choose a vehicle, walk to it and get into the driver's seat.
Start with board for a nearby vehicle and unwanted to leave the wrong seat.
On the fourth level, fetch can send the unit back along the road for a vehicle."""
import math

from driver.geometry import bearing, flat, half_turn, off_line
from driver.levels import level4, level5, level6, level7
from driver.look import LET_GO
from driver.walk import push_ticks

# a vehicle this far off is gone to, and one that the unit was just thrown from is still its own
NEAR, OWN_NEAR = 16.0, 3.0
FETCHED_NEAR = 2.2          # horizontal search radius for boarding while walking back for a vehicle
MAX_BOARD_DISTANCE = 30.0
VEHICLE_SEARCH_TICKS, ROLLING_SEARCH_TICKS = 30, 6
MOVES = 0.05                # its speed a second at or above which it is allowed to stop first
AGAIN = 6000                # ticks to wait after giving up boarding after a press or before fetching the same vehicle again
EXIT_RETRY_TICKS = 75       # wait between presses to leave an unwanted seat
BOARDING_TICKS = 900        # time limit for a boarding attempt, reset while waiting for the wingman
PRESS_WAIT_TICKS = 45       # give the game time to act on a press before trying again
ACTION = "+0 press x-button 35t"            # the action button, held as long as getting in or out asks
WALKS, TRIES = 25, 6        # pushes toward one, and presses beside it, at most
SEAT_PITCH = -15.0          # look down toward the seat, in degrees
# the seat is within reach from so near; pushes made there that did not bring the unit to its place, after which it
# presses from where it is: something wedges it in
IN_REACH, PUSHES = 1.25, 4
ON_FOOT = ("board", "pending", "retreat", "take", "rush", "return", "hunted")                  # keys of s dropped in a seat
# keys of s dropped as a ride ends: no way back leads past it
WALKED = ("trail", "trail_healed", "retreat", "restored", "return", "take")


def nearest_road_point(road, pos):
    """Return the index of the closest road point, counting height differences four times."""
    return min(range(len(road)), key=lambda k: flat(road[k], pos) + 4.0 * abs(road[k][2] - pos[2]))


def nearest_segment(road, pos, ends):
    """Return both endpoints and the OffLine distances for the nearest segment seen from above.
    Each index in ends identifies a candidate by its second endpoint."""
    segments = ((road[k - 1], road[k]) for k in ends)
    return min(((a, b, off_line(a, b, pos)) for a, b in segments), key=lambda segment: segment[2].beside)


def point_on_segment(a, b, along):
    """Return the road point at fraction along, stopping at either endpoint."""
    k = max(0.0, min(1.0, along))
    return tuple(m + k * (n - m) for m, n in zip(a, b))


def adjacent_segment(road, pos, index):
    """Choose the nearer of the segments that meet at this road point."""
    return nearest_segment(road, pos, range(max(1, index), min(len(road), index + 2)))


class Boarding:
    """Chooses a vehicle for the unit, walks it to a seat and tries to get it in and out of unwanted seats.
    s["board"] tracks the current attempt, s["ridden"] the vehicles driven and s["refused"] those given up after
    TRIES presses. s["board_bad"] gives the tick each vehicle's wait counts from.

    Of an attempt, "t0" is the tick its time counts from, and "handle" and "kind" name the vehicle. "walks" counts
    pushes toward it and jumps to WALKS when the unit gets stuck. "walked" counts pushes since the last press.
    "tries" counts the presses, "held" is the tick of the last
    one or None, and "faced" counts the turns of the view since then. "turned" records a press to turn the vehicle
    upright. It clears when beside_seat sees the vehicle upright. "near" is the least distance recorded while more
    than 1.5 from the place to stand at. "stuck" counts consecutive checks there without a gain of more than 0.4
    over the best distance. "beside" counts pushes in a row made within IN_REACH of the seat, and "sides" gives the
    order the sides are tried in."""

    # ---- entering and leaving seats

    def press_seat_action(self):
        """Release the sticks and trigger and press the action button to enter or leave a seat."""
        self.send(LET_GO + (ACTION,))

    def forget(self, names):
        for k in names:
            self.s.pop(k, None)

    def unwanted(self, tick, reads, pos):
        """Try to leave an unwanted seat. Return True while the unit occupies one.
        The button that picks up a fallen enemy's weapon can put the unit in a gunner's seat instead.
        Record the seat's location so the unit stops looking for weapons there."""
        s, seat, u = self.s, self.s.get("seat"), self.s.get("unseat")
        if self.level == 7 and self.goal in level7.IN_FLIGHT + ("land7",) or s.get("later") and seat and \
                seat["seat"] and self.later_boarding():
            return False                    # (it is meant to be in that one)
        if not seat:
            if u:
                s.pop("unseat")
                self.reset_walk()
                self.log("t%d out of the seat at %s after %d ticks" % (tick, self.where(pos), tick - u["t0"]))
            return False
        if not u or u["t0"] > tick or u["handle"] != seat["handle"]:
            if seat["seat"] == 0 and (s.get("ride") or self.to_drive(reads, pos, seat)):
                return False
            self.forget(ON_FOOT)
            self.fight_end(tick, "in a seat")
            u = s["unseat"] = {"t0": tick, "handle": seat["handle"], "asked": -1000}
            s.setdefault("seat_bad", []).append(tuple(seat["place"]))
            self.log("t%d in seat %d of something at %s that is not to be driven: out of it" % (
                tick, seat["seat"], self.where(seat["place"])))
        if tick - u["asked"] >= EXIT_RETRY_TICKS:
            u["asked"] = tick
            self.press_seat_action()
        return True

    def to_drive(self, reads, pos, seat):
        """Whether the driver's seat it sits in is one of a vehicle that the level has a road for."""
        return self.level > 3 and self.ride_allowed(pos) and any(
            v.handle == seat["handle"] and v.kind in self.rides() for v in self.vehicles(reads, True))

    # ---- into one

    def ride_allowed(self, pos):
        """Return whether the level and the unit's progress allow a ride here.
        The fourth level always allows one. The fifth allows one through goal 2073 while x is below RIDE_TO.
        Levels six and seven require the goal board6. Once the unit visits volume 80 on level six,
        it must wait for global 27 before boarding again."""
        if self.level in (6, 7):
            return self.goals[self.s.get("goal", 0)] == "board6" and \
                    (not self.peeked() or bool(self.s["globals"].get(27)))
        return self.level != 5 or self.s.get("goal", 0) <= level5.GOALS.index(2073) and \
                self.frame(pos)[0] < level5.RIDE_TO

    def board(self, tick, reads, pos, fw):
        """Walk to an undriven vehicle and try the action button from each side in turn.
        Prefer a nearby vehicle the unit has driven before and wait for it to stop rolling.
        Otherwise choose the nearest eligible vehicle at rest.
        Return True while the attempt takes this sample, including waits between moves and presses."""
        s = self.s
        if not self.o["ride"] or self.level == 3 or s.get("later") or not self.ride_allowed(pos):
            s.pop("board", None)
            return False
        if not 0 <= tick - s.get("free_look", -1000) < 600 and not s.get("board"):
            s["free_look"] = tick
            self.tell_free(tick, reads)
        if self.level == 4 and (s["goal"] < level4.GOALS.index(level4.RIDE_FROM) or self.goal == 1065 and
                                self.frame(pos)[1] > level4.LAST_GAP - 1.0):
            s.pop("board", None)
            return False
        car = s.get("other_car")            # (the wingman's, on the sixth level)
        if car and self.wingman_still_boards(tick - car.get("since", tick)):
            if s.get("board"):
                s["board"]["t0"] = tick     # (its own time begins after the wait)
            return False
        b = s.get("board")
        if b and (b["t0"] > tick or b["handle"] in s.get("refused", ())):
            s.pop("board")
            b = None
        b = b or self.choose_vehicle(tick, reads, pos)
        if not b:
            return False
        v = next((v for v in self.vehicles(reads) if v.handle == b["handle"]), None)
        if not v or tick - b["t0"] > BOARDING_TICKS or b["tries"] >= TRIES or b["walks"] >= WALKS or \
                flat(v.place, pos) > MAX_BOARD_DISTANCE:
            self.not_boarded(tick, pos, b, v)
            return False
        pend = s.get("pending")
        if (pend and tick < pend["t0"] + pend["n"] + 4
                or b["held"] is not None and tick < b["held"] + PRESS_WAIT_TICKS):
            return True
        s.pop("pending", None)
        self.to_seat(tick, pos, fw, b, v)
        return True

    def tell_free(self, tick, reads):
        """The vehicles that nobody drives, to the log, when there is something new."""
        s, free = self.s, self.vehicles(reads)
        barred = s.get("barred") or []
        now = sorted(v.handle for v in free), sorted(v[0] for v in barred)
        if now == s.get("board_free"):
            return
        s["board_free"] = now
        self.log("t%d %d objects in use, %d of them vehicles; that nobody drives: %s%s" % (
            tick, *s["pool_seen"], "; ".join("kind %d at %s" % (v.kind, self.where(v.place))
                                             for v in free[:8]) or "none",
            "; not to be entered: " + "; ".join("kind %d at %s, %s" % (kind, self.where(place), why)
                                                for _, kind, place, why in barred[:8]) if barred else ""))

    def choose_vehicle(self, tick, reads, pos):
        """Choose a vehicle, release the controls, reset the walk and return the attempt stored in s["board"].
        Prefer a nearby vehicle the unit has driven before. Otherwise choose the nearest one at rest.
        Search every 30 ticks, or every six while all the nearby vehicles it has driven are rolling.
        Return None between searches, while waiting for one to stop or when none qualifies."""
        s = self.s
        if 0 <= tick - s.get("board_look", -1000) < VEHICLE_SEARCH_TICKS:
            return None
        s["board_look"] = tick
        if self.level == 5 and tick < s.get("board_tick", tick + 1):
            # (the level's ticks begin again after its opening, with the vehicle in place)
            s.pop("board_bad", None)
        s["board_tick"] = tick
        bad = s["board_bad"] = {k: at for k, at in s.get("board_bad", {}).items() if tick - AGAIN <= at <= tick}
        reach = FETCHED_NEAR if s.get("fetching") and s.get("return") else NEAR
        near = [v for v in self.vehicles(reads) if v.handle not in bad and v.handle not in s.get("refused", ()) and
                flat(v.place, pos) <= reach and
                abs(v.place[2] - pos[2]) <= 1.8 and not self.friends_take(v) and
                (v.up > 0.5 or self.is_own(v, pos))]
        for v in near:
            if v.handle not in s.setdefault("vehicles_seen", set()):
                s["vehicles_seen"].add(v.handle)
                self.log("t%d a vehicle of kind %d that nobody drives at %s, %.1f away, %d sitting in it" % (
                    tick, v.kind, self.where(v.place), flat(v.place, pos), v.sitting))
        own = [v for v in near if self.is_own(v, pos)]
        if own and min(v.speed for v in own) >= MOVES:
            s["board_look"] = tick - (VEHICLE_SEARCH_TICKS - ROLLING_SEARCH_TICKS)
            return None
        near = [v for v in own or near if v.speed < MOVES]
        if not near:
            return None
        v = min(near, key=lambda v: flat(v.place, pos))
        s["board"] = {"t0": tick, "handle": v.handle, "kind": v.kind, "walks": 0, "walked": 0, "tries": 0, "faced": 0,
                      "held": None, "turned": False}
        self.send(LET_GO)
        s.pop("pending", None)
        self.reset_walk()
        self.log("t%d to the vehicle at %s, %.1f away" % (tick, self.where(v.place), flat(v.place, pos)))
        return s["board"]

    def friends_take(self, v):
        """Whether to leave the vehicle for the unit's friends. On the sixth level the middle vehicle is theirs
        until the unit first reaches the volume that starts the waits."""
        return self.level == 6 and abs(v.place[1]) <= level6.FRIENDS_LINE and not self.peeked()

    def is_own(self, v, pos):
        return v.handle in self.s.get("ridden", ()) and flat(v.place, pos) <= OWN_NEAR

    def not_boarded(self, tick, pos, b, v):
        """Gives up the attempt to board the vehicle and records when the unit may try again.
        The wait is shorter without a press, shortest if the vehicle is too far away.
        After a press it rules out the vehicle through tick + AGAIN, and after TRIES presses it refuses the vehicle."""
        s = self.s
        self.log("t%d not into the vehicle (%s) after %d walks and %d tries, at %s" % (
            tick, "%.2f away" % flat(v.place, pos) if v else "gone or taken", b["walks"], b["tries"], self.where(pos)))
        s.setdefault("board_bad", {})[b["handle"]] = tick if b["tries"] else tick - AGAIN + (
            10 if v and flat(v.place, pos) > MAX_BOARD_DISTANCE else 300)
        if b["tries"] >= TRIES:
            s.setdefault("refused", set()).add(b["handle"])
        s.pop("board")
        self.reset_walk()

    def to_seat(self, tick, pos, fw, b, v):
        """Take the next step toward the seat, turn to face it or press the action button.
        Try the sides the game allows, starting with the nearest.
        If the vehicle lies on its side, approach its center from the unit's current direction.
        The same button turns it upright."""
        over = v.up <= 0.5
        if b["turned"] and v.speed >= MOVES:
            return                          # (it is on its way back up)
        seat, spot = self.beside_seat(pos, b, v, over)
        d = flat(pos, spot)
        if d > 1.5:
            # (four checks without a gain of more than 0.4 over the best distance suggest an obstruction)
            b["stuck"] = 0 if d < b.get("near", 1e9) - 0.4 else b.get("stuck", 0) + 1
            b["near"] = min(d, b.get("near", 1e9))
            if b["stuck"] >= 4:
                b["walks"] = WALKS
                return
        if d > 0.25 and (b["held"] is None or b["walked"] < 3) and b.get("beside", 0) < PUSHES:
            b["walks"], b["walked"] = b["walks"] + 1, b["walked"] + 1
            b["beside"] = b.get("beside", 0) + 1 if flat(pos, seat) <= IN_REACH else 0
            self.push(pos, fw, spot, push_ticks(d, least=4, most=30), tick, "away")
            return
        yaw, pitch = self.view(fw)
        if self.view_turning(tick, yaw, pitch):
            return
        err = half_turn(bearing(pos, seat) - yaw)
        if (abs(err) > 20.0 or abs(pitch - SEAT_PITCH) > 25.0) and b["faced"] < 4:
            b["faced"] += 1
            self.turn_view(err, SEAT_PITCH - pitch, tick, yaw, pitch)
            return
        self.send([ACTION])
        b.update(held=tick, tries=b["tries"] + 1, walked=0, faced=0, beside=0, turned=over)
        if over:
            self.log("t%d the vehicle lies on its side, its up at %.2f: the action button beside it, %.2f from its "
                     "middle, to turn it back up (try %d)" % (
                tick, v.up, flat(pos, v.place), b["tries"]))
        else:
            self.log("t%d the action button at the vehicle, %.2f from its middle and %.2f from the seat, %+.0f degrees "
                     "off its way, the view %+.0f degrees off the seat (try %d)" % (
                         tick, flat(pos, v.place), flat(pos, seat),
                         half_turn(bearing(seat, pos) - math.degrees(v.heading)), err, b["tries"]))

    def beside_seat(self, pos, b, v, over):
        """The seat's own place (the vehicle's, where it lies on its side), and the place beside it to
        stand at for this try."""
        if over or b["turned"]:
            b.pop("sides", None)
            b["turned"] = b["turned"] and over
        if over:
            away = bearing(v.place, pos)
            return v.place, (v.place[0] + 0.9 * math.cos(math.radians(away)),
                             v.place[1] + 0.9 * math.sin(math.radians(away)))
        reach, (ahead, left), sides = self.rides()[b["kind"]]
        ch, sh = math.cos(v.heading), math.sin(v.heading)
        seat = v.place[0] + ahead * ch - left * sh, v.place[1] + ahead * sh + left * ch

        def beside(side):
            way = v.heading + math.radians(side)
            return seat[0] + reach * math.cos(way), seat[1] + reach * math.sin(way)
        order = b.setdefault("sides", sorted(sides, key=lambda side: flat(beside(side), pos)))
        return seat, beside(order[b["tries"] % len(order)])

    # ---- back for one

    def fetch(self, tick, reads, pos):
        """Start a walk back along the road to an undriven vehicle. Return True when the walk begins.
        The unit must be on foot on the fourth level's road with its shield up and no recent hit.
        Go back at most RIDE_BACK along the road. Prefer a vehicle the unit has driven before.
        Wait more than AGAIN ticks before fetching the same vehicle again."""
        s = self.s
        if not self.o["ride"] or self.level != 4 or s["goal"] < level4.GOALS.index(level4.RIDE_FROM) or \
                self.goal == 1065 or \
                0 <= tick - s.get("fetch_look", -1000) < 60 or not self.calm(tick):
            return False
        s["fetch_look"] = tick
        here = self.on_road(self.frame(pos), 6.0)
        if here is None:
            return False
        s.pop("fetching", None)
        found = [f for f in (self.to_fetch(tick, pos, v, here) for v in self.vehicles(reads)) if f]
        if not found:
            return False
        _, long, there, v = min(found, key=lambda f: f[:3])
        s["fetched"][v.handle] = tick
        s.get("board_bad", {}).pop(v.handle, None)
        # (follow the road to its nearest point in the list, then to the closest spot on an adjoining segment)
        road, q = level4.ROAD, self.frame(v.place)
        a, b, line = adjacent_segment(road, q, there)
        last = point_on_segment(a, b, line.along)
        s["return"] = [self.world(q) for q in road[there:here + 1][::-1] + (last,)]
        s["return_from"], s["fetching"] = tick + 900, v.handle          # (1,800 ticks in all for a walk of this length)
        self.log("t%d back along the road for the vehicle of kind %d at %s, %.0f of road" % (
            tick, v.kind, self.where(v.place), long))
        return True

    @staticmethod
    def on_road(q, most):
        """Return the index of the road point nearest q.
        Return None if the nearer adjoining segment is more than most away horizontally
        or the road point differs from q in height by more than 2.0."""
        road = level4.ROAD
        k = nearest_road_point(road, q)
        _, _, line = adjacent_segment(road, q, k)
        return k if line.beside <= most and abs(road[k][2] - q[2]) <= 2.0 else None

    def to_fetch(self, tick, pos, v, here):
        """Return (new, road distance, road point index, vehicle), or None if the trip is not worth making.
        new is False for a vehicle the unit has driven before, so fetch prefers it.
        The index identifies the road point nearest the vehicle."""
        s, road = self.s, level4.ROAD
        there, new = self.on_road(self.frame(v.place), 4.0), v.handle not in s.get("ridden", ())
        if there is None or there > here or flat(v.place, pos) <= FETCHED_NEAR or v.up <= 0.5 or v.speed >= MOVES or \
                v.handle in s.get("refused", ()) or \
                tick - AGAIN <= s.setdefault("fetched", {}).get(v.handle, -10000) <= tick or new and \
                v.handle in s.get("board_bad", {}):
            return None
        long = sum(flat(road[k - 1], road[k]) for k in range(there + 1, here + 1))
        return (new, long, there, v) if long <= level4.RIDE_BACK else None
