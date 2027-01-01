"""Guide the unit onto the walking platform for the fifth level's last fight.

Start with Platform.cross_and_fight for the crossing and Platform.fight_on_board for the fight.
Platform.platform tracks the moving body. Platform.deck records when the unit gets on or off.
Routes on the platform use the body's coordinates, (ahead, left, up) from its foot. In them the lower floor is 1.2 high
and the upper floor 3.0. The roof over the slope rises from 3.6 at its back end to 4.9."""
import math
import struct

from driver import watches
from driver.geometry import SPEED, Box, axes_of, flat, off_line
from driver.levels.level5 import LEDGE
from driver.objects import PLACE

MACHINE = 7                 # object type in the pool
MACHINE_TAG_OFFSET = 4      # byte offset of the definition identifier in the machine type record
MACHINE_TAG_SIZE = 4        # bytes in the identifier, also at the start of each object

# In the platform's frame, DECK gives opposite corners of the upper landing area.
# DECK_DOWN follows the central slope to volume 85 on the lower floor. LOWER_FLOOR gives its corner and extent.
# ACROSS is the horizontal reach used by at_rim and free_rim. Even beyond it, at_rim can take over
# within 1.6 of the chosen rim point.
DECK = ((-4.6, -2.2, 3.2), (6.0, 2.2, 3.2))
DECK_DOWN = [(4.0, 0.0, 2.96), (2.0, 0.0, 2.96), (-0.6, 0.0, 2.96), (-1.2, 0.0, 2.88), (-2.6, 0.0, 2.04),
             (-4.0, 0.0, 1.2)]
LOWER_FLOOR = ((-4.91, -1.74, 1.18), (1.98, 3.41, 1.84))
ACROSS = 4.7

# The slope joins the two floors. Footing, enemy counts and tactics use different heights along it.
UPPER_FROM, ROOF_FROM = 2.7, 3.8
LOWER_CREW_BELOW = 2.5
REFUGE_FROM = 2.4           # count threats on either side from this height when choosing a route to the roof
HOLD_FRONT_ABOVE = 2.2      # at or below this height the unit can continue down during the quiet wait
# BESIDE_LEDGE lists the places the unit may jump from as offsets in x from LEDGE, negative to the west, in the order in
# which it tries them. They leave out what stands along the rim west of LEDGE: a crate 0.9 from it, a mounted gun 2.0 and
# another crate 3.1. A friend within 6 of the unit blocks the jump if it is within BLOCKER_RADIUS of the start and
# within MAX_PATH_OFFSET of the line to the platform, unless it stands 0.3 or more behind the start.
BESIDE_LEDGE, BLOCKER_RADIUS, MAX_PATH_OFFSET = (0.0, -0.5, -3.9), 1.5, 0.45
RIM_REACH = 0.35            # so far back from the ledge's rim the unit still stands at it
WEST_OF_LEDGE = 0.35        # a unit at the rim farther west than this may jump from where it stands
RIM_HELD_FOR = 600          # ticks for which a place is left out after something held the unit before it
PLATFORM_STILL_TICKS = 120  # wait for the platform to stop before crossing
# The passage from the slope to the front is 0.8 wide, so enemies come one at a time.
# QUIET is the wait in ticks at the front after arrival, a fight or a hit. While enemies remain above, the stand
# at the rim lasts up to four times as long (fights_from_rim).
DECK_FRONT = [(0.8, 1.6, 2.96), (3.4, 1.5, 2.96), (3.7, 0.6, 2.96), (4.0, 0.0, 2.96)]
QUIET = 900
# those on the lower floor stand with their eyes elsewhere, so they are called up: from the slope's head a grenade or
# two down to its foot, or a shot, and back to the front. So many quiet ticks before each call, and so many completed
# calls before the unit goes down
SLOPE_HEAD = [(4.0, 0.0, 2.96), (2.0, 0.0, 2.96), (0.4, 0.0, 2.96), (-0.5, 0.0, 2.96)]
SLOPE_FOOT, CALL_QUIET, CALLS = (-4.3, 0.0, 1.2), 300, 3
# Ticks between attempts, from arrival to the deadline, and from the last attempt to the return to the front.
CALL_INTERVAL, CALL_DEADLINE, RETURN_DELAY = 75, 400, 45
LURE_UNTIL_FRONT = 40       # last visit number at which being spotted can prompt another return
# the roof over the slope, which few see, for a hurt unit: by one of the two lanes beside it to its back end and up;
# and from it off its front
ROOF = [(3.4, 1.5, 2.96), (0.8, 1.6, 2.96), (-3.8, 1.4, 3.56), (-4.2, 0.6, 3.56), (-3.6, 0.0, 3.72), (-2.4, -0.1, 4.3)]
OFF_ROOF = [(-2.4, -0.1, 4.3), (0.2, -0.3, 4.89), (2.2, -0.3, 4.89), (3.1, 0.0, 2.96), (4.0, 0.0, 2.96)]


class Platform:
    """The fight on the platform. A place of its body's frame is (ahead, left, up) from the foot of
    its body, which moves."""

    # ---- the platform itself

    def platform(self, tick, reads, pos):
        """Track the platform's position and body axes in s["platform"]. "still" is the tick it stopped.
        Movement of less than 0.3 between readings counts as still.
        "place" is the object's position and "body" its first node's Axes in world space.
        Volumes 84, 85, 86 and 116 use the body's frame (src/scripts/trigger_volumes.cpp)."""
        s, p = self.s, self.s.get("platform")
        if p and p["tick"] <= tick < p["tick"] + 60:
            return
        place, body = self.find_platform(reads) or (None, None)
        now = s["platform"] = {"tick": tick, "place": place, "body": body, "said": p and p["said"], "still": tick}
        if body:
            if p and p.get("body") and math.dist(p["body"].place, body.place) < 0.3:
                now["still"] = p["still"]
            if not now["said"] or math.dist(now["said"], body.place) > 1.0:
                now["said"] = body.place
                self.log("t%d the platform's foot at %s, its body at %s, facing %.0f degrees, %.1f from the unit" % (
                    tick, self.where(place), self.where(body.place), math.degrees(math.atan2(body.forward[1], body.forward[0])),
                    math.dist(body.place, pos)))

    def find_platform(self, reads):
        """Return the platform's position and body axes, or None if no active machine matches.
        The platform uses the level's first machine definition. Its axes are None if the node read fails."""
        types = reads.get(watches.MACHINE_TYPES)
        pool = self.pool(reads) if isinstance(types, int) else ()
        kind = self.memory(types + MACHINE_TAG_OFFSET, MACHINE_TAG_SIZE) if pool else None
        if not kind:
            return None
        for _, active, sort, address in pool:
            if not active or sort != MACHINE or not address:
                continue
            raw = self.memory(address, watches.OBJECT_PREFIX_SIZE)
            if raw and raw[:MACHINE_TAG_SIZE] == kind:
                node = self.memory(watches.node_address(address, raw), watches.NODE_SIZE)
                return struct.unpack_from("<3f", raw, PLACE), axes_of(node) if node else None
        return None

    def world_to_platform(self, pos):
        """A place of the world in the platform's body's frame, or None while the body is not read."""
        body = (self.s.get("platform") or {}).get("body")
        return body and tuple(sum((pos[k] - body.place[k]) * way[k] for k in range(3)) for way in body[:3])

    def platform_to_world(self, q):
        """A place of the body's frame in the world, or None while the body is not read."""
        body = (self.s.get("platform") or {}).get("body")
        return body and tuple(body.place[k] + sum(q[i] * body[i][k] for i in range(3)) for k in range(3))

    def platform_footing(self, to, reach):
        """Return whether a step of length reach that ends at to, a place of the world, has floor there.
        On board, check to against the roof from height 3.8 up and against the upper floor from 2.7 up.
        Assume floor below 2.7. Return False if the body cannot be read.
        Before boarding, check only the ledge, from x 1072.0 on, and return None west of that.
        A step longer than 0.6 must end farther from the ledge's south rim."""
        if self.s.get("on_deck") is not None:
            at = self.world_to_platform(to)
            if at is None:
                return False
            if at[2] >= ROOF_FROM:
                return -3.6 <= at[0] <= 2.2 and abs(at[1]) <= 0.6
            return at[2] < UPPER_FROM or -1.5 <= at[0] <= 4.9 and abs(at[1]) <= 1.9
        x, y, _ = self.frame(to)
        return None if x < 1072.0 else 1072.5 <= x <= 1077.45 and (637.9 if reach > 0.6 else 637.4) <= y <= 643.0

    def crew(self, low, high):
        """Return enemies on the platform at heights from low inclusive to high exclusive in the body's frame.
        Include enemies whose combined body and shield strength is positive or unknown.
        Each entry gives the record, squad, combined strength or None, and position in the body's frame."""
        got = []
        for a in self.foes():
            q = self.world_to_platform(a.place) if a.left is None or a.left > 0.0 else None
            if q and -6.5 <= q[0] <= 7.0 and abs(q[1]) <= 3.0 and low <= q[2] < high:
                got.append((a.record, a.squad, a.left, q))
        return got

    def deck(self, seconds, tick, pos):
        """Set s["on_deck"] to the boarding tick or None. Discard the old trail and route on either transition.
        The upper height limit is 3.9 before boarding and 5.3 afterward, so the higher roof counts too."""
        s, at = self.s, self.world_to_platform(pos)
        on = at is not None and self.goal == "aboard5" and \
            -6.0 <= at[0] <= 7.0 and abs(at[1]) <= 2.9 and 0.6 <= at[2] <= (3.9 if s.get("on_deck") is None else 5.3)
        if on == (s.get("on_deck") is not None):
            return
        if on:
            s.update(on_deck=tick, lower_visit_at=None, fronts=0, fronts_due=1, lured=None, calls=0, call=None, roof5=None)
            self.log("%.1f s t%d: on the platform, at (%.2f, %.2f, %.2f) of its body's frame" % ((seconds, tick) + at))
        else:
            s["on_deck"] = s["lower_visit_at"] = None
            self.log("%.1f s t%d: off the platform again at %s" % (seconds, tick, self.where(pos)))
        self.drop_trail()
        self.reset_walk()

    # ---- onto it

    def cross_and_fight(self, seconds, tick, pos, fw):
        """Guide the unit from the ledge onto the stopped platform and fight its crew.
        Return True while handling the rim, the crossing or the fight on board.
        Return False to let the caller approach the ledge, including when the body cannot be read."""
        if self.world_to_platform(pos) is None:
            return False
        if self.s.get("on_deck") is not None:
            self.fight_on_board(seconds, tick, pos, fw)
            return True
        return self.at_rim(seconds, tick, pos, fw)

    def off_curb(self, tick, pos, fw):
        """Push the unit off the ledge's east curb, which has no floor behind it. Return True while it is there."""
        s, here, pend = self.s, self.frame(pos), self.s.get("pending") or {}
        if here[0] > 1077.5 and here[1] < 641.6 and s.get("on_deck") is None:
            if pend.get("why") != "curb" or not self.pending_push(tick, extra=2):
                self.push(pos, fw, self.unframe((1077.0, max(here[1], 637.6))) + (pos[2],), 8, tick, "curb", pace=0.5)
            return True
        if pend.get("why") == "curb":
            s.pop("pending")
        return False

    def at_rim(self, seconds, tick, pos, fw):
        """Move to the rim, fight from there if needed, then cross to the upper floor.
        Return True while handling these steps. The platform must stand still for at least 120 ticks.
        The landing must be no more than 0.8 above the unit or 5.0 below it.
        The unit must be within ACROSS of the landing or within 1.6 of the rim point
        chosen by free_rim. Both distances are horizontal.
        Return False if any of these requirements fails."""
        s, at = self.s, self.world_to_platform(pos)
        if not 0 <= tick - s.get("crew_said", -10 ** 6) < 150:
            s["crew_said"] = tick
            self.log("t%d the platform's crew: %s" % (tick, "; ".join("%d of squad %s %s at (%.1f %.1f %.1f)" % (
                (n, squad, "-" if left is None else "%.2f" % left) +
                tuple(q)) for n, squad, left, q in self.crew(0.4, 5.6)) or "nobody"))
        low, high = DECK
        to = self.platform_to_world([min(max(at[k], low[k] + 0.6), high[k] - 0.6) for k in (0, 1)] + [3.2])
        pend = s.get("pending")
        waits = self.pending_push(tick, extra=40)
        if pend and not waits:
            self.note_held_rim(tick, pos, pend)
        rim = self.free_rim(tick, pos, to)
        far, back = flat(to, pos), flat(self.frame(pos), rim)
        if tick - s["platform"]["still"] < PLATFORM_STILL_TICKS or not -0.8 <= pos[2] - to[2] <= 5.0 or \
                far > ACROSS and back > 1.6:
            return False
        if waits:
            return True
        s.pop("pending", None)
        if back > RIM_REACH and abs(self.frame(pos)[2] - LEDGE[2]) <= 0.5:       # (a jump from farther back falls short)
            self.to_rim(tick, pos, fw, rim)
        elif not self.fights_from_rim(seconds, tick, pos, fw, to):
            s["crossings"] = s.get("crossings", 0) + 1
            self.log("%.1f s t%d: across to the platform, %.1f away and %.1f below, from %s (%d)" % (
                seconds, tick, far, pos[2] - to[2], self.where(pos), s["crossings"]))
            if self.push(pos, fw, to, int(far / SPEED) + 6, tick, "across", jump=far > 1.5):
                s["pending"]["jump"] = far > 1.5            # (allowed to end before a fight, as every jump that has begun)
        return True

    def behind_crates(self, pos):
        """Whether a grenade that the unit throws on its way to the platform could come back from the crates on the ledge:
        as long as it is not on board and stands more than RIM_REACH behind the ledge's rim."""
        return self.goal == "aboard5" and self.s.get("on_deck") is None and self.frame(pos)[1] - LEDGE[1] > RIM_REACH

    def note_held_rim(self, tick, pos, pend):
        """Note in s["rims_held"] the place along the rim that a push went for, if something held the unit: it moved less
        than 0.1."""
        if pend["why"] == "rim" and flat(pos, pend["from"]) < 0.1:
            x_offset = self.frame(pend["target"])[0] - LEDGE[0]
            self.s.setdefault("rims_held", {})[round(x_offset, 1)] = tick
            self.log("t%d held at %s, before the place %.1f west of the ledge's end" % (tick, self.where(pos), -x_offset))

    def free_rim(self, tick, pos, to):
        """Choose a starting point for the jump to the platform.
        A unit that hits a friend falls short, and the game may save a checkpoint there.
        If the unit is already at the rim more than 0.35 and at most 3.9 units west of LEDGE
        and within jumping distance, try the point of the rim just there first. Then try LEDGE and the remaining offsets in
        BESIDE_LEDGE in order, but none before which something held the unit in the last
        RIM_HELD_FOR ticks. Return the first clear point, or LEDGE if there is none."""
        held = [x_offset for x_offset, at in self.s.get("rims_held", {}).items() if 0 <= tick - at < RIM_HELD_FOR]
        friends = [self.frame(a.place) for a in self.s.get("actors") or () if not self.enemy(a.team) and
                   math.dist(a.place, pos) <= 6.0]
        here = self.frame(pos)
        here_x = here[0] - LEDGE[0]
        stands = BESIDE_LEDGE[-1] <= here_x < -WEST_OF_LEDGE and here[1] - LEDGE[1] <= RIM_REACH and flat(to, pos) <= ACROSS
        for x_offset in ((here_x,) if stands else ()) + tuple(x for x in BESIDE_LEDGE if x not in held):
            rim = (LEDGE[0] + x_offset, *LEDGE[1:])
            if not any(flat(rim, f) <= BLOCKER_RADIUS and f[1] < rim[1] + 0.3 and
                       off_line(rim, self.frame(to), f).beside <= MAX_PATH_OFFSET for f in friends):
                return rim
        return LEDGE

    def to_rim(self, tick, pos, fw, rim):
        """Slowly to a place at the ledge's rim, by the lane beside the crates."""
        here = self.frame(pos)
        lane = rim if abs(here[0] - rim[0]) <= 0.15 or here[1] < 638.0 else (rim[0], 638.5)
        self.push(pos, fw, self.unframe(lane) + (pos[2],), max(4, int(flat(here, lane) / (0.5 * SPEED))), tick,
                  "rim", pace=0.5)

    def fights_from_rim(self, seconds, tick, pos, fw, to):
        """Hold the rim for up to 4 * QUIET ticks while enemies remain above. A gap over 300 ticks resets the wait.
        With one left and the shield nearly full, cross after 200 ticks. If any were seen during this stand,
        allow 150 ticks after the last sighting, fight or hit once the deck clears.
        Return True while holding the rim. The jump check counts every enemy in a narrower area than crew,
        including those with zero strength and those exactly at the upper height limit."""
        s, up = self.s, []
        for a in self.foes():
            q = self.world_to_platform(a.place)
            if abs(q[0]) <= 6.5 and abs(q[1]) <= 3.0 and 2.3 <= q[2] <= 4.6:
                up.append(a.place)
        since, last, above = s.get("rim5") or (tick, tick, None)
        if not 0 <= tick - last <= 300:
            since, above = tick, None
        if up:
            above = tick
        s["rim5"] = (since, tick, above)
        alone = len(up) == 1 and tick - since >= 200 and self.healed()
        waits = tick - since < 4 * QUIET if up else (
            above is not None and tick - max(above, self.last_fight_tick(tick)) < 150)
        if alone or not waits:
            return False
        if up and s.get("rim_said") != since:
            s["rim_said"] = since
            self.log("%.1f s t%d: %d on the platform's upper floor: the stand at the rim, %s" % (
                seconds, tick, len(up), self.where(pos)))
        if not self.look_at(min(up, key=lambda p: math.dist(p, pos)) if up else to, pos, fw, tick):
            self.send(["+0 stick left 0 0"])
        return True

    def last_fight_or_hit(self):
        """Return the latest recorded fight end or hit, which can be ahead of the clock after a setback."""
        return max((self.s.get("fight") or {}).get("ended", 0), self.s.get("hit_at", 0))

    def last_fight_tick(self, tick):
        """The last tick of a fight or a hit, 0 where that is of a later game time."""
        last = self.last_fight_or_hit()
        return last if last <= tick else 0

    # ---- on board

    def convert_platform_way(self, way):
        """Convert a route on the moving platform to the start's frame for approach."""
        return [self.frame(self.platform_to_world(q)) for q in way]

    def walk_on_board(self, name, place, way, pos, fw, tick, seconds, wide=1.0):
        """approach for places of the body's frame. True once the unit is there."""
        body = self.s["platform"]["body"]
        box = Box(*body[:3], self.platform_to_world([v - 0.5 * wide for v in place]), (wide, wide, 1.2))
        return self.approach(name, box, pos, fw, tick, seconds, {name: self.convert_platform_way(way)})

    def stand_and_look(self, place, pos, fw, tick):
        """A stand with the view at a place of the body's frame."""
        self.s.pop("pending", None)
        if not self.look_at(self.platform_to_world(place), pos, fw, tick):
            self.send(["+0 stick left 0 0"])

    def end_call(self, at):
        """Clear the call, record its tick and request one more visit to the front."""
        s = self.s
        s["call"], s["last_call_at"], s["fronts_due"] = None, at, s.get("fronts", 0) + 1

    def fight_on_board(self, seconds, tick, pos, fw):
        """Recover on the roof if needed, then hold the front and draw enemies up the slope.
        Above HOLD_FRONT_ABOVE, wait for QUIET ticks without a fight or hit before going down.
        At or below that height the unit can continue down without the wait.
        Visit volume 85, return to the front and wait again before hunting survivors.
        "fronts_due" gives the requested visit number. "fronts" takes that value when the unit reaches the front."""
        s, high = self.s, self.world_to_platform(pos)[2]
        if self.burster(tick):
            self.change_weapon(tick)
        if self.on_roof(seconds, tick, pos, fw):
            return
        below, latest = self.crew(0.4, LOWER_CREW_BELOW), self.last_fight_or_hit()
        quiet = tick - max(s["on_deck"], s.get("front_at") or 0, self.last_fight_tick(tick))
        if s.get("call") and s["call"]["tick"] < latest <= tick:
            # Keep the start tick so the interruption resets the count on the next call.
            self.end_call(s["call"]["tick"])
        if s.get("fronts", 0) < s.get("fronts_due", 1):
            self.to_front(seconds, tick, pos, fw)
        elif s.get("call") or below and s.get("calls", 0) < CALLS and quiet >= CALL_QUIET and high > HOLD_FRONT_ABOVE:
            self.call_up(seconds, tick, pos, fw)
        elif quiet < QUIET and high > HOLD_FRONT_ABOVE:
            self.stand_and_look((-1.2, 0.0, 3.2), pos, fw, tick)
        elif not s.get("lower_visit_at"):
            body = s["platform"]["body"]
            box = Box(*body[:3], self.platform_to_world(LOWER_FLOOR[0]), LOWER_FLOOR[1])
            if self.approach("deck5", box, pos, fw, tick, seconds, {"deck5": self.convert_platform_way(DECK_DOWN)}):
                s["lower_visit_at"], s["fronts_due"], s["calls"], s["last_call_at"] = tick, s.get("fronts_due", 1) + 1, 0, None
                self.reset_walk()
        elif not self.hunt(seconds, tick, pos, fw, 14.0):
            self.forget_spent(tick)
            self.rest(fw, tick)

    def to_front(self, seconds, tick, pos, fw):
        """To the stand at the upper floor's front: off the roof, by the lane beside the slope, up
        the slope, or straight."""
        s, (x, y, z) = self.s, self.world_to_platform(pos)
        if flat(self.frame(pos), self.frame(self.platform_to_world(DECK_FRONT[-1]))) <= 0.6 and \
                abs(z - DECK_FRONT[-1][2]) <= 0.8:
            s["fronts"], s["front_at"], s["lured"] = s.get("fronts_due", 1), tick, None
            self.reset_walk()
            self.log("%.1f s t%d: at the platform's front, at %s" % (seconds, tick, self.where(pos)))
            return
        if z >= ROOF_FROM:
            way = OFF_ROOF
        elif x < 0.5:
            way = [(a, math.copysign(b, y), c) for a, b, c in ROOF[2::-1]] + DECK_FRONT[-1:] if abs(y) > 1.1 and \
                    z >= 2.6 else DECK_DOWN[::-1]
        else:
            way = DECK_FRONT
        self.walk_on_board("front5", DECK_FRONT[-1], way, pos, fw, tick, seconds)

    def call_up(self, seconds, tick, pos, fw):
        """Draw enemies up from the lower floor and send the unit back to the front.
        From the head of the slope, aim at its foot. Try up to two grenades on the first call
        and one on later calls. Fire a shot if the unit has no grenades.
        Each completed call adds one to "calls" and requests another visit to the front.
        A fight or hit during a call cancels it. A fight or hit after the last call resets the count
        when the next call begins."""
        s, call = self.s, self.s.get("call")
        if call is None:
            if s.get("last_call_at") is not None and self.last_fight_or_hit() > s["last_call_at"]:
                s["calls"] = 0
            if not self.walk_on_board("call5", SLOPE_HEAD[-1], SLOPE_HEAD, pos, fw, tick, seconds, 0.7):
                return
            call = s["call"] = {"tick": tick, "call_tries": 0, "at": -1000}
            self.reset_walk()
            self.log("%.1f s t%d: at the slope's head, %s: %d on the lower floor, grenades %s" % (
                seconds, tick, self.where(pos), len(self.crew(0.4, LOWER_CREW_BELOW)), s.get("grenades")))
        held = sum(s.get("grenades") or (0, 0))
        most = 1 if not held or s.get("last_call_at") else 2
        more = call["call_tries"] < most and tick - call["tick"] < CALL_DEADLINE
        if more and tick - call["at"] >= CALL_INTERVAL:
            if self.look_to(self.platform_to_world(SLOPE_FOOT), pos, fw, tick):
                return
            call["call_tries"] += 1
            call["at"] = tick
            self.send(["+0 stick left 0 0", "+0 press %s 4t" % ("left-trigger" if held else "right-trigger")])
            self.log("t%d %s down the slope from %s" % (tick, "a grenade" if held else "a shot", self.where(pos)))
        elif not more and tick - call["at"] >= RETURN_DELAY:
            self.end_call(tick)
            s["calls"] = s.get("calls", 0) + 1
            self.reset_walk()

    def refuge(self, seconds, tick, pos):
        """Start and track a retreat to the roof without fighting.
        A recent hit on the upper floor can trigger a retreat when the shield is below 0.45.
        Choose the side with fewer enemies. Return True while the unit is on its way there,
        for up to 500 ticks. on_roof handles the walk and recovery."""
        s, at, r = self.s, self.world_to_platform(pos), self.s.get("roof5")
        if s.get("on_deck") is None or at is None:
            s["roof5"] = None
            return False
        if r is None:
            if self.shield_now(1.0) >= 0.45 or not REFUGE_FROM <= at[2] < ROOF_FROM or \
                    tick - s.get("hit_at", -10000) > 60 or \
                    tick - (s.get("roofed") or -10000) < 600:
                return False
            near = [q for q in (self.world_to_platform(a.place) for a in self.foes()) if abs(q[0]) <= 7.0 and
                    0.8 <= abs(q[1]) <= 3.0 and q[2] >= REFUGE_FROM]
            left = sum(1 for q in near if q[1] > 0)
            right = len(near) - left
            take_left = left < right or (left == right and at[1] >= 0)
            r = s["roof5"] = {"tick": tick, "side": 1 if take_left else -1}
            s["call"], s["lured"], s["roofed"] = None, None, tick
            self.fight_end(tick, "to the roof")
            s.pop("pending", None)
            self.reset_walk()
            self.log("%.1f s t%d: shield %.2f at %s: to the platform's roof by its %s side" % (
                seconds, tick, self.shield_now(), self.where(pos), "left" if r["side"] > 0 else "right"))
        if r.get("there"):
            return False
        if tick - r["tick"] > 500:
            s["roof5"] = None
        return s["roof5"] is not None

    def on_roof(self, seconds, tick, pos, fw):
        """Takes the unit to the roof and keeps it there until the shield is nearly full and the roof has been
        quiet long enough. Returns True on the way there and while recovering."""
        s, roof = self.s, self.s.get("roof5")
        if not roof:
            return False
        if not roof.get("there"):
            if self.walk_on_board("roof5", ROOF[-1], [(a, b * roof["side"], c) for a, b, c in ROOF], pos, fw,
                                  tick, seconds):
                roof["there"] = tick
                self.reset_walk()
                self.log("%.1f s t%d: on the platform's roof, at %s, shield %.2f, after %d ticks" % (
                    seconds, tick, self.where(pos), self.shield_now(), tick - roof["tick"]))
            return True
        if not self.healed() or tick - max(roof["there"], self.last_fight_tick(tick)) < 150:
            self.stand_and_look((-4.4, 0.0, 3.6), pos, fw, tick)
            return True
        s["roof5"], s["fronts_due"] = None, s.get("fronts", 0) + 1
        self.reset_walk()
        self.log("%.1f s t%d: off the roof again to the front" % (seconds, tick))
        return False

    def lure(self, tick, pos):
        """Calls the unit back to the front without a fight so enemies follow it up the slope one at a time.
        The return requires a nearby enemy to see the unit, either low on the slope or after a shot or throw.
        Returns True while fighting is suppressed on the way back."""
        s, at, since = self.s, self.world_to_platform(pos), self.s.get("lured")
        if s.get("on_deck") is None or at is None:
            return False
        if since is not None:
            return 0 <= tick - since <= 360
        called = (s.get("call") or {}).get("call_tries", 0) > 0
        if s.get("roof5") or at[2] >= UPPER_FROM and not called or s.get("fronts_due", 1) > LURE_UNTIL_FRONT or \
                not any(self.sees(a) for a in self.foes(pos, 9.0)):
            return False
        self.fight_end(tick, "back up to the front")
        s["lured"] = tick
        if called:
            self.end_call(tick)
        else:
            s["fronts_due"] = s.get("fronts_due", 1) + 1
        s.pop("hunted", None)
        self.reset_walk()
        self.log("t%d seen on the way down, at %s: back up to the platform's front" % (tick, self.where(pos)))
        return True

    def burster(self, tick):
        """Return True to switch away from an explosive weapon on the enclosed deck.
        The other weapon must have ammunition and the last switch must be at least 60 ticks ago."""
        s, (_, other) = self.s, self.s.get("rounds") or (0, 0)
        if s.get("on_deck") is None or s.get("weapon") is None or s.get("bursting", -1) != s["weapon"] or \
                not other or tick - s.get("swapped", -1000) < 60:
            return False
        self.log("t%d on board with a weapon that bursts: the other one, %d rounds" % (tick, other))
        return True
