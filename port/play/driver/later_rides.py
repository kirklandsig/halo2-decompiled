"""Off the ground on the later levels: jumps with a run-up, the seats of flying vehicles, and the cars of enemies."""
import math

from driver import watches
from driver.flying import LEAD
from driver.geometry import flat, half_turn, heading
from driver.later_steps import SLOW, SLOW_SPEED
from driver.look import LET_GO, move_stick
from driver.objects import INDEX_MASK, NONE
from driver.other_player import CAR_HOLD, OWN_APPROACH_TICKS, OWN_SIDES, SEAT_BEHIND, SEAT_BESIDE, offered_seat
from driver.planned_walk import RUN
from driver.watches import parked_specs, triple

RUN_UP, IN_AIR = 130, 100   # ticks a run-up and the jump after it may take
# ticks for the way round a parked vehicle to one of its sides, and for the stand there, before the next side is tried
ROUND_FOR, BESIDE_FOR = 400, 120
# the read of what the game offers the first player to use, a seat among them (offered_seat)
OFFER = watches.other_specs(1).offer
CAR_PREFERENCE = 8.0        # subtract this distance from the car already being pursued
ON_CAR = 3.4                # maximum horizontal distance to the target actor for a boarding attempt


def approach_ticks(distance):
    """Allow 3 to 12 ticks to approach a parked vehicle at an estimated 0.05 units per tick."""
    return max(3, min(12, int(distance / 0.05)))


class LaterRides:
    """Each of these is one sample of a step of the waits."""

    def later_spring(self, seconds, tick, reads, pos, fw, goal, place, front, edge):
        """Jump across a wide gap. Start at front, run toward place and press the jump button just before edge.
        Schedule the press when the horizontal distance to the edge minus 0.1 is at most 16 ticks of running.
        If the unit is already past the edge, schedule it immediately.
        Restart the approach if someone blocks the run long enough for it to time out."""
        s, r = self.s, self.s.get("later_spring")
        if r and not 0 <= tick - r["t"] <= (IN_AIR if r["up"] else RUN_UP):
            r = s["later_spring"] = None
        if r is None:
            distance = flat(pos, front)
            if distance > 1.5 or abs(pos[2] - front[2]) > 1.0:
                self.later_go(seconds, tick, reads, pos, fw, goal, {"point": front, "near": 0.4})
                return
            if distance > 0.45:
                self.step_to(pos, fw, front, max(4, min(12, int(distance / SLOW_SPEED))), tick, pace=SLOW)
                return
            if self.look_at(place, pos, fw, tick, 10.0):
                return
            r = s["later_spring"] = {"t": tick, "up": False}
            s.pop("later_way", None)
        if r["up"]:
            return
        past = (pos[0] - edge[0]) * (place[0] - edge[0]) + (pos[1] - edge[1]) * (place[1] - edge[1]) > 0.0
        left = 0.0 if past else flat(pos, edge) - 0.1
        off = heading(pos, place) - math.atan2(fw[1], fw[0])
        lines = ["+0 drop", "+0 stick left %.3f %.3f" % move_stick(-math.sin(off), math.cos(off))]
        if left / RUN <= 16:
            r.update(up=True, t=tick)
            lines += ["+%dt press a-button 4t" % int(left / RUN), "+75t stick left 0 0"]
            self.log("t%d %s: the jump from %s, %.1f before the edge" % (tick, goal, self.where(pos), left))
        else:
            lines.append("+40t stick left 0 0")
        self.send(lines)
        s["later_moves"] = True

    # ---- flying vehicles

    def later_air(self, seconds, tick, reads, pos, fw):
        """Handle the current step if the unit occupies the pilot's seat and the step is take, fly or land.
        Return True when this takes the sample, so the driver skips walking, fighting and driving."""
        seat = self.s.get("seat")
        if not seat or seat["seat"] or self.step_name() not in ("take", "fly", "land"):
            return False
        self.later_walk(seconds, tick, reads, pos, fw, self.goal)
        return True

    def later_take(self, seconds, tick, reads, pos, fw, goal, objects):
        """Into the seat of the last of these parked vehicles: from one side after the other, the view on it, and the
        action button held once the game offers the seat. With more players the first of them is the wingman's
        (shared_campaign.py hands it on); a level parks none for any other.
        s["later_take"] keeps "since", the tick this began; "t", the tick of the last sample; "side", the count of sides
        tried; "beside", whether the unit is at that side; "at", the tick its way round or its stand there began; and
        "held", the tick of the last press."""
        s, boarding = self.s, self.s.get("later_take")
        seen_at = boarding["t"] if boarding else None
        if not boarding or seen_at > tick + 2 or tick - seen_at > 300:
            boarding = s["later_take"] = {"since": tick, "side": 0, "at": tick, "held": -1000, "beside": False}
        boarding["t"] = tick
        cars = self.parked(reads, objects)
        two = self.wingman is not None and self.o["menus"].startswith("shared") and len(cars) > 1
        s["other_car"] = cars[0] if two else None
        if two and self.wingman_still_boards(tick - boarding["since"]):
            if flat(pos, cars[0]["place"]) > 5.0:
                self.later_go(seconds, tick, reads, pos, fw, goal, {"point": cars[0]["place"], "near": 4.0})
            else:
                self.later_stop()
            return
        if not cars:
            self.later_stop()
            return
        offer, at = reads.get(OFFER), cars[-1]["place"]
        if tick - boarding["held"] < CAR_HOLD:
            return
        if offered_seat(offer) == 0:
            boarding["held"] = tick
            self.log("t%d %s: the seat is offered, the action button from %s" % (tick, goal, self.where(pos)))
            self.press_seat_action()
        elif flat(pos, at) > 3.5:
            self.later_go(seconds, tick, reads, pos, fw, goal, {"point": at, "near": 2.6})
            boarding["at"] = tick
        else:
            self.round_parked(tick, pos, fw, boarding, at, heading((0.0, 0.0), cars[-1]["forward"]))

    @staticmethod
    def parked(reads, objects):
        """Return the vehicles with these script object numbers that can be read, in the same order. Each is a
        dictionary in the form that OtherPlayer.look takes for a car: "handle", "place", "forward", "seats", and "own"
        for a vehicle that is not the first player's."""
        got = []
        for n in objects:
            handle, place, ahead = (reads.get(w) for w in parked_specs(n))
            place, ahead = triple(place), triple(ahead)
            if isinstance(handle, int) and handle & INDEX_MASK != NONE and place and ahead:
                got.append({"handle": handle & 0xffffffff, "place": place, "forward": ahead, "seats": 2,
                            "own": True})
        return got

    def round_parked(self, tick, pos, fw, boarding, at, head):
        """Round a parked vehicle to one of its sides, from behind first, and in to its seat from there: a unit that
        stands upon it is offered nothing."""
        side = head + math.radians(OWN_SIDES[boarding["side"] % len(OWN_SIDES)])
        here = heading(at, pos)
        by = half_turn(math.degrees(side - here))
        side_since = boarding["at"]
        if not boarding["beside"]:
            way = here + math.radians(max(-40.0, min(40.0, by)))
            to = at[0] + 2.2 * math.cos(way), at[1] + 2.2 * math.sin(way), pos[2]
            if flat(pos, at) > 1.7 and abs(by) < 15.0:
                boarding.update(beside=True, at=tick)
            elif tick - side_since > ROUND_FOR:
                boarding.update(side=boarding["side"] + 1, at=tick)       # (something stands on the way round)
            else:
                self.step_to(pos, fw, to, approach_ticks(flat(pos, to)), tick, pace=0.8)
            return
        spot = (at[0] - SEAT_BEHIND * math.cos(head) + SEAT_BESIDE * math.cos(side),
                at[1] - SEAT_BEHIND * math.sin(head) + SEAT_BESIDE * math.sin(side), pos[2])
        if tick - side_since > BESIDE_FOR:
            boarding.update(side=boarding["side"] + 1, at=tick, beside=False)
        elif flat(pos, spot) > 0.25 and tick - side_since < OWN_APPROACH_TICKS:
            self.step_to(pos, fw, spot, approach_ticks(flat(pos, spot)), tick, pace=0.7)
        else:
            self.look_to(at, pos, fw, tick, 8.0)

    def later_fly(self, seconds, tick, pos, line, down):
        """Along a line of places in the air: at its end to and fro over the last stretch until the step's condition
        holds, or, with down, out of the vehicle."""
        s, r = self.s, self.s.get("later_flight")
        if not self.flight_goes_on(r, line, tick):
            r = s["later_flight"] = self.begin_flight(seconds, tick, pos, line, min(
                range(1, len(line)), key=lambda k: math.dist(pos, self.along(line, k, pos, 0.0))))
        ticks, moved, s["in_flight"] = tick - r["tick"], math.dist(pos, r["last"]), tick
        if not ticks:
            return
        r["tick"], r["last"] = tick, pos
        if self.wingman_still_boards(tick - r["t0"]):
            return
        last, end = len(line) - 1, line[-1]
        while r["i"] < last and (math.dist(pos, line[r["i"]]) < 5.0 or self.is_past(line, r["i"], pos)):
            r["i"] += 1
        to, far, there = self.along(line, r["i"], pos, LEAD), flat(pos, end), r["i"] == last
        if there and not down:
            to = line[last - 1 if r.get("turned") else last]
            if math.dist(pos, to) < 6.0:
                r["turned"] = not r.get("turned")
                to = line[last - 1 if r["turned"] else last]
        if there and down and far < 2.5 and pos[2] < end[2] + 2.2:
            self.lands(tick, pos, r)
            return
        self.steer(tick, pos, r, to, 0.5 if there and down and far < 12.0 else 1.0, ticks, moved)
        s["later_moves"] = True

    # ---- cars of enemies

    def middle_of_actor(self, reads, a):
        """Return the world position of the center of the actor's unit, or a.place if it cannot be read."""
        return self.world_middle(self.actor_unit_address(reads, a)) or a.place

    def later_board(self, seconds, tick, reads, pos, fw, squads):
        """Onto the car of one of these squads with the action button, beside it, and blows from there
        until it is off again."""
        s, on = self.s, self.s.get("on_car_since")
        if on and on > tick:
            on = s["on_car_since"] = None
        if s.get("seat"):
            self.on_car(seconds, tick, pos, squads, on)
            return
        if on:
            s["on_car_since"] = None
            s.pop("later_way", None)
            self.log("%.1f s t%d: off the car after %d ticks, at %s" % (seconds, tick, tick - on, self.where(pos)))
        cars = [(a.record, self.middle_of_actor(reads, a)) for a in s.get("actors") or () if a.squad in squads]
        if cars:
            self.to_car(seconds, tick, reads, pos, fw, cars)
        elif not self.later_hunt(seconds, tick, reads, pos, fw):
            self.later_stop()

    def on_car(self, seconds, tick, pos, squads, on):
        """Attack from the car at intervals of at least 40 ticks.
        After 100 ticks aboard, use a grenade instead of a blow in odd 40-tick intervals counted
        from boarding. A tank needs a grenade placed inside it.
        After 60 ticks aboard, try to get off if actors are visible in the readings but none
        of the listed squads is nearby."""
        s = self.s
        if not on:
            on = s["on_car_since"] = tick
            self.log("%.1f s t%d: on the car, seat %d, at %s" % (seconds, tick, s["seat"]["seat"], self.where(pos)))
        crew = any(a.squad in squads and math.dist(a.place, pos) < 7.0 for a in s.get("actors") or ())
        if not crew and s.get("actors") and tick - on > 60:
            if not 0 <= tick - s.get("used_at", -1000) < 90:
                s["used_at"], button = tick, ("x-button", "a-button")[tick // 90 % 2]
                self.log("t%d nobody of theirs is left in the car: off it by %s" % (tick, button))
                self.send(LET_GO + ("+0 press %s 30t" % button,))
        elif not 0 <= tick - s.get("blow_at", -1000) < 40:
            s["blow_at"] = tick
            self.send(LET_GO + ("+0 tap %s" % ("left-trigger" if tick - on > 100 and (tick - on) // 40 % 2 else
                                               "b-button"),))

    def to_car(self, seconds, tick, reads, pos, fw, cars):
        """To the nearest of these cars (or the one gone to already, as long as it is not much farther),
        and the button beside it."""
        s = self.s
        current = s.get("later_car")
        record, at = min(cars, key=lambda car: math.dist(car[1], pos) - (CAR_PREFERENCE if car[0] == current else 0.0))
        s["later_car"] = record
        if flat(pos, at) > ON_CAR or abs(pos[2] - at[2]) > 2.5:
            w = s.get("later_way")
            if w and w["key"] == ("foe", record) and w["aim"] and math.dist(w["aim"], at) > 2.5 and \
                    not 0 <= tick - w["asked_at"] < 90:
                s.pop("later_way")          # (it has driven on)
            self.later_go(seconds, tick, reads, pos, fw, ("foe", record), {"point": tuple(at), "near": 1.2})
        elif not self.look_at(at, pos, fw, tick, 20.0) and not 0 <= tick - s.get("used_at", -1000) < 50:
            s["used_at"] = tick
            self.log("t%d the action button beside the car, %.1f away and %+.1f high, from %s" % (
                tick, flat(pos, at), at[2] - pos[2], self.where(pos)))
            self.send(["+0 drop", "+0 stick left 0 0.6", "+0 stick right 0 0", "+0 press x-button 30t",
                       "+32t stick left 0 0"])
            s["later_moves"] = True
