"""Off the ground on the later levels: jumps with a run-up, the seats of flying vehicles, and the cars of enemies."""
import math
import struct

from driver import watches
from driver.flying import LEAD
from driver.geometry import flat, half_turn, heading
from driver.look import move_stick
from driver.planned_walk import RUN
from driver.watches import parked_specs, triple

RUN_UP, IN_AIR = 130, 100   # ticks a run-up and the jump after it may take
SIDES = (180, 140, -140, 110, -110)         # the sides a parked flying vehicle is taken from, in degrees from its front
SEAT_BEHIND = 0.34          # where its seat's marker is, behind its middle
# ticks of the way round it to a side, and of the stand there, before the next side
ROUND_FOR, BESIDE_FOR = 400, 120
WAIT_FOR_OTHER = 1500       # ticks the first player waits until the second one has a vehicle too
# what the game offers the first player to use (other_specs in watches.py has the others'), and its kinds
# that are a seat in a vehicle
OFFER, OFFERED = "g_player_control_globals->0x80", (4, 5, 6)
ON_CAR = 3.4                # how near the middle of a car the action button takes the unit onto it


class LaterRides:
    """Each of these is one sample of a step of the waits."""

    def later_spring(self, seconds, tick, reads, pos, fw, goal, place, front, edge):
        """A jump over a wide gap: from the first place at a run toward the other, the button pressed just before the
        edge. A run that is not there in time, since somebody stands in the way, begins anew."""
        s, r = self.s, self.s.get("later_run")
        if r and not 0 <= tick - r["t"] <= (IN_AIR if r["up"] else RUN_UP):
            r = s["later_run"] = None
        if r is None:
            if flat(pos, front) > 1.5 or abs(pos[2] - front[2]) > 1.0:
                self.later_go(seconds, tick, reads, pos, fw, goal, {"point": front, "near": 0.4})
                return
            if flat(pos, front) > 0.45:
                self.step_to(pos, fw, front, max(4, min(12, int(flat(pos, front) / 0.046))), tick, pace=0.7)
                return
            if self.look_at(place, pos, fw, tick, 10.0):
                return
            r = s["later_run"] = {"t": tick, "up": False}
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
        """In the seat of a flying vehicle that the goal's present step is about: its flight, before every rule of the
        walk, the fight and the roads. True while it sits there."""
        seat = self.s.get("seat")
        if not seat or seat["seat"] or self.step_name() not in ("take", "fly", "land"):
            return False
        self.later_walk(seconds, tick, reads, pos, fw, self.goal)
        return True

    def later_take(self, seconds, tick, reads, pos, fw, goal, objects):
        """Into the seat of the last of these parked vehicles: from one side after the other, the view on it, and the
        action button held once the game offers the seat. With more players the first of them is the second one's
        (shared_campaign.py hands it on); a level parks none for a third."""
        s, t, second = self.s, self.s.get("later_take"), self.second
        if not t or t["t"] > tick + 2 or tick - t["t"] > 300:
            t = s["later_take"] = {"since": tick, "side": 0, "at": tick, "held": -1000, "beside": False}
        t["t"] = tick
        cars = self.parked(reads, objects)
        two = second is not None and self.o["menus"].startswith("shared") and len(cars) > 1
        s["other_car"] = cars[0] if two else None
        if two and tick - t["since"] < WAIT_FOR_OTHER and second.sits is None and \
                cars[0]["handle"] not in second.refused:
            if flat(pos, cars[0]["place"]) > 5.0:
                self.later_go(seconds, tick, reads, pos, fw, goal, {"point": cars[0]["place"], "near": 4.0})
            else:
                self.later_stop()
            return
        if not cars:
            self.later_stop()
            return
        offer, at = reads.get(OFFER), cars[-1]["place"]
        if tick - t["held"] < 60:
            return
        if isinstance(offer, int) and offer & 0xffff in OFFERED and not offer >> 16 & 0xff:
            t["held"] = tick
            self.log("t%d %s: the seat is offered, the action button from %s" % (tick, goal, self.where(pos)))
            self.press_out()
        elif flat(pos, at) > 3.5:
            self.later_go(seconds, tick, reads, pos, fw, goal, {"point": at, "near": 2.6})
            t["at"] = tick
        else:
            self.round_parked(tick, pos, fw, t, at, heading((0.0, 0.0), cars[-1]["forward"]))

    @staticmethod
    def parked(reads, objects):
        """Those of a script's vehicles that are read, as another player's part takes them."""
        got = []
        for n in objects:
            handle, place, ahead = (reads.get(w) for w in parked_specs(n))
            place, ahead = triple(place), triple(ahead)
            if isinstance(handle, int) and handle & 0xffff != 0xffff and place and ahead:
                got.append({"handle": handle & 0xffffffff, "place": place, "forward": ahead, "seats": 2,
                            "own": True, "object": n})
        return got

    def round_parked(self, tick, pos, fw, t, at, head):
        """Round a parked vehicle to one of its sides, from behind first, and in to its seat from there: a unit that
        stands upon it is offered nothing."""
        side, here = head + math.radians(SIDES[t["side"] % len(SIDES)]), heading(at, pos)
        by = half_turn(math.degrees(side - here))
        if not t["beside"]:
            way = here + math.radians(max(-40.0, min(40.0, by)))
            to = at[0] + 2.2 * math.cos(way), at[1] + 2.2 * math.sin(way), pos[2]
            if flat(pos, at) > 1.7 and abs(by) < 15.0:
                t.update(beside=True, at=tick)
            elif tick - t["at"] > ROUND_FOR:
                t.update(side=t["side"] + 1, at=tick)       # (something stands on the way round)
            else:
                self.step_to(pos, fw, to, max(3, min(12, int(flat(pos, to) / 0.05))), tick, pace=0.8)
            return
        spot = (at[0] - SEAT_BEHIND * math.cos(head) + 0.9 * math.cos(side), at[1] - SEAT_BEHIND * math.sin(head) +
                0.9 * math.sin(side), pos[2])
        if tick - t["at"] > BESIDE_FOR:
            t.update(side=t["side"] + 1, at=tick, beside=False)
        elif flat(pos, spot) > 0.25 and tick - t["at"] < 60:
            self.step_to(pos, fw, spot, max(3, min(12, int(flat(pos, spot) / 0.05))), tick, pace=0.7)
        else:
            self.look_to(at, pos, fw, tick, 8.0)

    def later_fly(self, seconds, tick, pos, line, down):
        """Along a line of places in the air: at its end to and fro over the last stretch until the step's condition
        holds, or, with down, out of the vehicle."""
        s, second, r = self.s, self.second, self.s.get("later_flight")
        if not self.flight_goes_on(r, line, tick):
            r = s["later_flight"] = self.begin_flight(seconds, tick, pos, line, min(
                range(1, len(line)), key=lambda k: math.dist(pos, self.along(line, k, pos, 0.0))))
        ticks, moved, s["in_flight"] = tick - r["tick"], math.dist(pos, r["last"]), tick
        if not ticks:
            return
        r["tick"], r["last"] = tick, pos
        car = s.get("other_car")
        if car and tick - r["t0"] < 1500 and second is not None and second.own is not None and second.sits is None and \
                car["handle"] not in second.refused:
            return                          # (the second player is still on its way to its own)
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
        """Where the middle of an actor's unit is: one that sits in something has its own place counted from there."""
        unit, pool = reads.get(watches.actor_specs(a[0])[1]), reads.get(watches.POOL)
        head = self.memory(pool + 12 * (unit & 0xffff), 12) if isinstance(unit, int) and isinstance(pool, int) else None
        raw = self.memory(struct.unpack("<HBBII", head)[4] + 0x30, 12) if head else None
        got = struct.unpack("<3f", raw) if raw else None
        return got if got and all(math.isfinite(x) and abs(x) < 1e5 for x in got) else a[3]

    def later_board(self, seconds, tick, reads, pos, fw, squads):
        """Onto the car of one of these squads with the action button, beside it, and blows from there
        until it is off again."""
        s, on = self.s, self.s.get("later_on")
        if on and on > tick:
            on = s["later_on"] = None
        if s.get("seat"):
            self.on_car(seconds, tick, reads, pos, squads, on)
            return
        if on:
            s["later_on"] = None
            s.pop("later_way", None)
            self.log("%.1f s t%d: off the car after %d ticks, at %s" % (seconds, tick, tick - on, self.where(pos)))
        cars = [(a[0], self.middle_of_actor(reads, a)) for a in s.get("actors") or () if a[1] in squads]
        if cars:
            self.to_car(seconds, tick, reads, pos, fw, cars)
        elif not self.later_hunt(seconds, tick, reads, pos, fw):
            self.later_stop()

    def on_car(self, seconds, tick, reads, pos, squads, on):
        """On the car: a blow every 40 ticks, every other one a grenade after a while, for a tank wants one put into it;
        off it once nobody is left in it."""
        s = self.s
        if not on:
            on = s["later_on"] = tick
            self.log("%.1f s t%d: on the car, seat %d, at %s" % (seconds, tick, s["seat"]["seat"], self.where(pos)))
        crew = any(a[1] in squads and math.dist(self.middle_of_actor(reads, a), pos) < 7.0
                   for a in s.get("actors") or ())
        if not crew and s.get("actors") and tick - on > 60:
            if not 0 <= tick - s.get("used_at", -1000) < 90:
                s["used_at"], button = tick, ("x-button", "a-button")[tick // 90 % 2]
                self.log("t%d nobody of theirs is left in the car: off it by %s" % (tick, button))
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 press %s 30t" % button])
        elif not 0 <= tick - s.get("blow_at", -1000) < 40:
            s["blow_at"] = tick
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0",
                       "+0 tap %s" % ("left-trigger" if tick - on > 100 and (tick - on) // 40 % 2 else "b-button")])

    def to_car(self, seconds, tick, reads, pos, fw, cars):
        """To the nearest of these cars (or the one gone to already, as long as it is not much farther),
        and the button beside it."""
        s = self.s
        record, at = min(cars, key=lambda car: math.dist(car[1],
                                                         pos) - (8.0 if car[0] == s.get("later_after") else 0.0))
        s["later_after"] = record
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
