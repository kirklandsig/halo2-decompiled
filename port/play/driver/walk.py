"""Walk to a goal along a known route, straight toward its volume or by grid search (search.py).

Start with Walk.approach. It checks the last push and chooses how to continue.
Walk.follow_way handles the next waypoint and obstacles on a known route.

A known route lists waypoints in the start's frame as (x, y), (x, y, height) or (x, y, height, "jump").
The code calls a route a way, and a line where it is one of several to the same goal. The option "hints" turns the
known routes on, and a push along one has the reason "hint".
In s, "known_line" selects a route and "known_point" its next waypoint.
"known_fails" counts consecutive pushes that move less than 0.3, excluding fine adjustments.
"known_over" marks a route as finished or abandoned."""
import math

from driver import levels
from driver.geometry import SPEED, box_at, center, flat, heading, inside, local
from driver.levels import level3, level7
from driver.look import move_stick
from driver.steps import project_step

NEAR, NEAR_JUMP = 0.45, 0.15                # how near a place counts as come to, and one that a jump begins at
SEARCH_FOR = 1200                           # ticks of a search before the known way is tried once more
# ticks of a push at most, and toward a place with a height, which a long one would drift off
PUSH, PUSH_LEVEL = 60, 14
# Where a push would otherwise cap at PUSH_LEVEL, it lasts RUN_PUSH ticks at most in a run or on a goal of HURRY.
# In a run an ordinary route push gives way to the next one after RUN_NEXT ticks or when it ends, whichever comes first.
RUN_PUSH, RUN_NEXT = 20, 12
# Allow two detour attempts on ordinary ground and six over the shaft.
# Moving to the next waypoint does not reset the count.
FAILURE_LIMIT, DETOUR_LIMIT, SHAFT_DETOUR_LIMIT = 3, 2, 6
STRAIGHT_FAILURE_LIMIT = 2
RUN_UP_AIM_LIMIT = 8                        # short pushes to line up a jump
JUMP_MISS_LIMIT = 12                        # failed jumps with a run-up
DROP_PUSH_LIMIT = 10                        # slow pushes onto the edge
DROP_PUSH_TICKS = 8                         # duration of each slow push
DROP_SETTLE_TICKS = 10                      # steady height for this long means the unit has stopped falling
RESTART_LIMIT, JUMP_RESTART_LIMIT = 4, 12   # restarts on the wrong floor, without and with a jump on the route
STAIR_RETRY_LIMIT = 4                       # returns to an earlier waypoint beside a stair
STALLED_PUSH_LIMIT = 4                      # pushes without getting more than 0.2 closer to the waypoint
SKIP_LIMIT, REJOIN_LIMIT = 3, 3             # skips ahead and changes of route, counted separately per goal
WAY_RETRY_LIMIT = 2                         # returns to a blocked route after a failed straight walk
WALK_STATE = ("pending", "search", "inside_since", "straight_fail", "no_way_said", "climb", "known_point", "known_fails",
              "known_over", "detours")
# and what else reset_walk forgets (forget_walk in levels/level2.py clears WALK_STATE alone)
WALK_MORE = ("stand_walks", "stand_said", "walk_way", "known_restarts", "hold_said", "hold_open", "known_line", "faced",
             "aims", "hunted", "foot", "search_kept", "drops", "falls", "rejoin_bad", "known_shut")


def push_ticks(far, least=6, most=PUSH, extra=2):
    """Return the duration of a push in ticks, adding the allowance before applying the limits."""
    return max(least, min(most, int(far / SPEED) + extra))


def counts_for_progress(push):
    """Return True for a push along a known route, excluding fine adjustments."""
    return bool(push) and push["why"] == "hint" and not push.get("aim")


class Walk:
    """How the driver walks. In all of it pos is the unit's place and fw the direction it faces, both in the world.

    s["pending"] is the push under way: "t0" its first tick, "n" its ticks, "from" and "target" its two ends, and
    "why" its reason. The reason is more than a word for the log: push_lasts, settle and follow_way read it.
    "hint" is a push along a known route, "straight" one at the volume's middle. "careful" forbids fire on the move,
    "aim" marks a fine adjustment that counts as no failure, and "up" a crouched jump up to a landing.
    A step of the search also has "cell", "to" and "floor" (search.py)."""

    # ---- the start's frame

    def frame(self, p):
        """A place of the world as one of the start's frame."""
        o, fa = self.s["origin"], self.s["start_facing"]
        dx, dy = p[0] - o[0], p[1] - o[1]
        return (dx * math.cos(-fa) - dy * math.sin(-fa), dx * math.sin(-fa) + dy * math.cos(-fa), p[2] - o[2])

    def unframe(self, q):
        """The x and y in the world of a place of the start's frame."""
        o, fa = self.s["origin"], self.s["start_facing"]
        return (o[0] + q[0] * math.cos(fa) - q[1] * math.sin(fa), o[1] + q[0] * math.sin(fa) + q[1] * math.cos(fa))

    def world(self, q):
        """The same with its height."""
        return self.unframe(q) + (q[2] + self.s["origin"][2],)

    def where(self, p):
        """A place's words for the log."""
        return "(%+.2f %+.2f z%+.2f)" % self.frame(p) if "origin" in self.s else "(world %.2f %.2f %.2f)" % p

    def push(self, pos, fw, target, ticks, tick, why, jump=False, pace=1.0):
        """Push toward target in world coordinates. pace scales the stick movement. Return False if already there.
        With jump set, jump 3 ticks into the push. For a "crouched" jump, extend the push by 6 ticks to clear the edge,
        with a minimum of 24 ticks. Start crouching 6 ticks after the jump and hold for at least 24 ticks."""
        dx, dy = target[0] - pos[0], target[1] - pos[1]
        far, ahead = math.hypot(dx, dy), math.hypot(fw[0], fw[1]) or 1.0
        if far < 1e-6:
            return False
        dx, dy, fx, fy = dx / far, dy / far, fw[0] / ahead, fw[1] / ahead
        stick = "+0 stick left %.3f %.3f" % move_stick(-(dx * -fy + dy * fx) * pace, (dx * fx + dy * fy) * pace)
        # (in a run the push before may still be on: its end is dropped, and that of a turn with it)
        over = ["+0 drop", "+0 stick right 0 0"] if "rush" in self.s else []
        if jump == "crouched":
            ticks = max(24, ticks + 6)
            self.send(over + [stick, "+3t press a-button 4t", "+6t press left-thumb %dt" % max(24, ticks - 6),
                       "+%dt stick left 0 0" % (ticks - 9)])
        elif jump:
            ticks = max(ticks, 12)
            self.send(over + [stick, "+3t press a-button 4t", "+%dt stick left 0 0" % (ticks - 3)])
        else:
            self.send(over + [stick, "+%dt stick left 0 0" % ticks])
        self.s["pending"] = {"t0": tick, "n": ticks, "from": pos, "target": target, "why": why}
        if jump or pace < 1.0:
            self.s["pending"]["careful"] = True         # (no fire on the move meanwhile)
        return True

    def pending_push(self, tick, extra=5):
        """Return True during a push and the extra ticks allowed for it to finish.
        A jump schedules the stick release at the end of the recorded duration."""
        push = self.s.get("pending")
        return bool(push) and tick < push["t0"] + push["n"] + extra

    def wait_for_push(self, tick):
        """Return True through the push and eight settling ticks, then clear the push and return False."""
        if self.pending_push(tick, extra=8):
            return True
        self.s.pop("pending", None)
        return False

    def reset_walk(self):
        """The walk begins again."""
        for k in WALK_STATE + WALK_MORE:
            self.s.pop(k, None)

    def past(self, goal):
        """Return True at or beyond the given level-three goal, or on any later level."""
        return self.level > 3 or goal in level3.GOALS and self.s.get("goal", -1) >= level3.GOALS.index(goal)

    def stand_at(self, goal, place, seconds, tick, pos, fw, near=1.0, floor=None):
        """Follow the goal's known route to place in the start's frame and stand within near units of it.
        If floor is given, the unit must also be within that many units of the target height to stand."""
        spot = self.world(place)
        if goal == "aboard5" and self.off_curb(tick, pos, fw):
            return
        if flat(pos, spot) <= near and (floor is None or abs(pos[2] - spot[2]) <= floor):
            self.rest(fw, tick)
        elif self.approach(goal, box_at(spot, 0.8 * near, 1.0), pos, fw, tick, seconds):
            self.reset_walk()

    # ---- into a volume

    def approach(self, goal, b, pos, fw, tick, seconds, ways=None):
        """Advance the walk by one sample. Return True inside box b and record the entry tick in s["inside_since"].
        Otherwise check the previous push before choosing the next step. ways overrides the usual routes by goal."""
        s, last = self.s, self.s.get("pending")
        if inside(pos, b):
            self.came_in(goal, pos, tick, seconds)
            return True
        if s.get("inside_since") is not None:
            self.log("t%d: out of volume %s again at %s" % (tick, goal, self.where(pos)))
        s["inside_since"] = None
        if last:
            if tick < last["t0"] + self.push_lasts(last):
                return False
            self.settle(last, pos, b, tick)
            s.pop("pending", None)
        if s.get("climb"):
            cx, cy = s["climb"]
            if self.push(pos, fw, (pos[0] + cx * 1.3, pos[1] + cy * 1.3), push_ticks(1.3), tick, "climb"):
                return False
        # Try the known route, a straight walk and a later waypoint on the route before starting a grid search.
        lines = self.lines_to(goal, pos, tick, ways)
        way = lines[s["known_line"]] if len(lines) > 1 else lines[0]
        if way and self.o["hints"] and not s.get("known_over") and "search" not in s and \
                self.follow_way(goal, way, lines, pos, fw, tick, last, ways is None):
            return False
        if "search" not in s and (self.walk_straight(goal, b, pos, fw, tick) or ways is None and
                                  self.way_again(goal, way, pos, tick)):
            return False
        self.search_step(goal, b, pos, fw, tick, seconds)
        return False

    def push_lasts(self, last):
        """Return the ticks from the start of a push until the driver judges it and can make the next one.
        Normally allow ten extra ticks. Allow at least 50 ticks in all for a jump up to a landing.
        On a known route, an ordinary push in a run gives way to the next one after at most RUN_NEXT
        ticks, or the unit would stand half the time. At a HURRY goal outside a run, the next push
        follows as soon as the ordinary push ends. Neither shortcut applies to careful pushes or
        fine adjustments."""
        if last.get("up"):
            return max(50, last["n"] + 10)
        if counts_for_progress(last) and not last.get("careful"):
            if "rush" in self.s:
                return min(RUN_NEXT, last["n"])
            if self.goal in levels.HURRY:
                return last["n"]
        return last["n"] + 10

    def came_in(self, goal, pos, tick, seconds):
        """Record the first tick inside the volume and release the move stick if a push is still pending."""
        s, search = self.s, self.s.get("search")
        if s.get("inside_since") is not None:
            return
        s["inside_since"] = tick
        if s.pop("pending", None):
            self.send(["+0 stick left 0 0"])
        self.log("%.1f s t%d: inside volume %s at %s%s" % (
            seconds, tick, goal, self.where(pos), " after %d steps, %d failed" % (search["steps"], search["failed"])
            if search else ""))

    def log_push_end(self, tick, why, pos, moved):
        """Log the end position and horizontal distance covered by a push."""
        self.log("t%d %s ended at %s: moved %.2f" % (tick, why, self.where(pos), moved))

    def settle(self, pend, pos, b, tick):
        """Judges the push that has ended."""
        s, why = self.s, pend["why"]
        moved, want = flat(pos, pend["from"]), flat(pend["target"], pend["from"])
        s.pop("climb", None)
        if why not in ("nudge", "away", "hint", "stand", "detour", "center") and moved >= 0.3:
            # (a box on another floor: a push that brought the unit nearer the box's height, on a stair
            # or a ramp, is made again)
            height, up = local(pos, b)[2], pos[2] - pend["from"][2]
            if height < -0.3 and up >= 0.15 or height > b.extent[2] + 0.3 and up <= -0.15:
                s["climb"] = ((pos[0] - pend["from"][0]) / moved, (pos[1] - pend["from"][1]) / moved)
                self.log("t%d the push went %.2f %s toward the box's height: the same way again" % (
                    tick, abs(up), "up" if up > 0 else "down"))
        if why == "straight":
            self.settle_straight(pend, pos, b, tick, moved, want)
        elif "search" in s and "cell" in pend:
            self.settle_step(pend, pos, tick, moved, want)
        else:
            self.log_push_end(tick, why, pos, moved)

    def settle_straight(self, pend, pos, b, tick, moved, want):
        """Update the count of consecutive straight walks that make too little progress toward the volume.
        At the start of a level, ignore pushes that barely move the unit near its starting point.
        The level may still prevent the player from moving."""
        s, gain = self.s, flat(pend["from"], center(b)) - flat(pos, center(b))
        if not s.get("moved_once") and moved < 0.3 and flat(pos, s["origin"]) <= 1.0:
            self.log("t%d the unit did not move (%.2f): no walk counted yet" % (tick, moved))
            return
        s["moved_once"] = True
        s["straight_fail"] = 0 if gain >= 0.1 and moved >= 0.3 * min(want, 6.0) else s.get("straight_fail", 0) + 1
        self.log("t%d straight walk ended at %s: moved %.2f, %.2f nearer (%d poor in a row)" % (
            tick, self.where(pos), moved, gain, s["straight_fail"]))

    def walk_straight(self, goal, b, pos, fw, tick):
        """A straight walk at the volume's middle, until two in a row make too little progress.
        Stop also when the horizontal distance to the middle is less than 0.5. True while the walk goes on."""
        s, c = self.s, center(b)
        away = flat(pos, c)
        if away < 0.5:
            s["straight_fail"] = STRAIGHT_FAILURE_LIMIT  # (at the box's middle and not inside: above or below it)
        if s.get("straight_fail", 0) >= STRAIGHT_FAILURE_LIMIT:
            return False
        if not self.face(c, pos, fw, tick):
            ticks = push_ticks(min(away, 6.0), most=90)
            self.log("t%d straight walk from %s at volume %s's middle %s, %.2f away, %d ticks" % (
                tick, self.where(pos), goal, self.where(c), away, ticks))
            self.push(pos, fw, c, ticks, tick, "straight")
        return True

    # ---- the known way

    def lines_to(self, goal, pos, tick, ways):
        """Return the main route and any alternatives that join it. Each LEADS entry gives an approach
        and the index where it joins the main route. When no route is under way, put the nearest one in
        s["known_line"]. Keep it unless the unit falls to the height of another route or rejoin changes it.
        After SEARCH_FOR ticks of a search, first put the search aside so that the known route is tried again."""
        s, own = self.s, ways is None
        way = (self.ways if own else ways).get(goal)
        if way and self.o["hints"] and own and "search" in s and \
                not 0 <= tick - s["search"].setdefault("from", tick) <= SEARCH_FOR:
            self.way_after_search(goal, tick)
        if not way or not own or way is not levels.WAYS.get(goal) or goal not in levels.LEADS:
            return [way]
        lines = [way] + [list(lead) + list(way[j:]) for lead, j in levels.LEADS[goal]]
        near = [line[self.nearest_point(line, pos)] for line in lines]
        best_index = min(range(len(near)), key=lambda i: self.off_place(near[i], pos))
        best, height = near[best_index], self.frame(pos)[2]
        now = near[s["known_line"]] if "known_point" in s and s.get("known_line", len(lines)) < len(lines) else None
        if now and len(best) > 2 and len(now) > 2 and height < now[2] - 1.2 and abs(height - best[2]) < 0.6:
            self.log("t%d fallen under the known way to volume %s at %s: by another line onto it" % (
                tick, goal, self.where(pos)))
            del s["known_point"]
            now = None
        if now is None:
            s["known_line"] = best_index
        return lines

    def way_after_search(self, goal, tick):
        """A known way that was given up for the search is walked once more from its nearest place; the search is kept
        for when that fails too."""
        s = self.s
        s["search_kept"] = s.pop("search")
        for k in ("known_over", "known_point", "known_line", "known_fails", "detours", "known_skips", "known_gain", "foot",
                  "known_restarts", "straight_fail", "climb", "no_way_said", "drops", "falls", "known_shut"):
            s.pop(k, None)
        self.log("t%d %d steps of search and not in volume %s: the known way again" % (
            tick, s["search_kept"]["steps"], goal))

    def way_again(self, goal, way, pos, tick):
        """Return True if the walk can resume at a later waypoint less than 3.0 away.
        Try this after a blocked route and a failed straight walk, before starting a search.
        Resume this way at most twice per goal."""
        s, again = self.s, self.s.setdefault("known_again", {})
        if not way or not self.o["hints"] or s.get("known_shut") is None or again.get(goal, 0) >= WAY_RETRY_LIMIT:
            return False
        first = s["known_shut"] + 1
        if first >= len(way):
            return False
        k = first + self.nearest_point(way[first:], pos)
        if self.off_place(way[k], pos) >= 3.0:
            return False
        again[goal] = again.get(goal, 0) + 1
        s["known_point"], s["known_fails"], s["detours"], s["straight_fail"], s["known_shut"] = k, 0, 0, 0, None
        s.pop("known_over")
        self.log(
            "t%d no nearer to volume %s by a straight walk, at %s: the known way again, from its point %d, %.2f "
            "away" % (
            tick, goal, self.where(pos), k + 1, flat(pos, self.unframe(way[k]))))
        return True

    def follow_way(self, goal, way, lines, pos, fw, tick, last, own):
        """Advance the walk along the known route. Return True if this uses the current sample.
        Return False if the route ends, the driver gives it up or it cannot push toward the next waypoint.
        The caller can then try another way to the goal."""
        s = self.s
        if "known_point" not in s:
            s["known_point"], s["known_fails"] = self.nearest_point(way, pos), 0
            self.log("t%d the known way to volume %s, from its point %d of %d, at %s" % (
                tick, goal, s["known_point"] + 1, len(way), self.where(pos)))
        if counts_for_progress(last):
            s["known_fails"] = s["known_fails"] + 1 if flat(pos, last["from"]) < 0.3 else 0
        self.after_jump(way, pos, tick, last)
        while s["known_point"] < len(way) and self.away_from(way, pos) < self.near_enough(way) and \
                self.level_with(way[s["known_point"]], pos):
            s["known_point"] += 1
            s["known_fails"] = s["aims"] = 0
        if self.over_drop(way, pos, fw, tick):
            return True
        self.off_the_way(way, pos, tick)
        if own and s["known_point"] < len(way) and self.reroute_if_stalled(goal, way, lines, pos, tick, last):
            return True
        ended = s["known_point"] >= len(way)
        if ended or s["known_fails"] >= FAILURE_LIMIT:
            if not ended and self.round_block(goal, way, lines, pos, fw, tick, own):
                return True
            s["known_over"] = True
            s["known_shut"] = None if ended else s["known_point"]
            self.log("t%d the known way to volume %s %s at %s" % (
                tick, goal, "is walked to its end" if ended else "is blocked before its point %d" % (s["known_point"] + 1),
                self.where(pos)))
            return False
        return self.push_on(goal, way, pos, fw, tick)

    def push_on(self, goal, way, pos, fw, tick):
        """Move toward the next waypoint. Return True if the unit waits for the view to turn or starts a push.
        Return False if neither happens. Jump up to marked landings. After a failed push, try a hop
        unless the unit is at an edge or the goal is in NO_HOP."""
        s, w = self.s, way[self.s["known_point"]]
        spot, away, up = self.unframe(w), self.away_from(way, pos), len(w) > 3
        if (up or "rush" not in s) and self.face(spot, pos, fw, tick, up):
            return True                     # (a run goes sideways or backward rather than stand while the view turns)
        self.log("t%d known way to volume %s: point %d of %d, %.2f away, from %s" % (
            tick, goal, s["known_point"] + 1, len(way), away, self.where(pos)))
        # (a landing about 1.0 up is jumped up to in one push, crouched in the air: that reaches 1.3 and not 1.08)
        jump = "crouched" if up else s["known_fails"] > 0 and not self.brink(pos) and goal not in levels.NO_HOP
        # (long pushes where the unit runs through under fire; short ones on the top floor of the seventh level, whose
        # walks are narrow and tilt)
        if goal != "web" and (len(w) != 3 or goal in level7.UP):
            most = PUSH
        else:
            most = RUN_PUSH if "rush" in s or goal in levels.HURRY else PUSH_LEVEL
        if self.near_enough(way) < NEAR and away < 0.6:
            s["aims"] = s.get("aims", 0) + 1            # (the last steps to a jump's run-up)
            if self.push(pos, fw, spot, max(2, int(away / SPEED * 0.8 + 0.5)), tick, "hint"):
                s["pending"]["aim"] = True
                return True
        if self.drops_to(way, s["known_point"], pos) and away < 1.5 and not jump and \
                self.push(pos, fw, spot, max(6, min(28, int((away - 0.35) / SPEED * 2.0))), tick, "hint", pace=0.5):
            return True                     # (the last steps to the foot of a drop: at half the pace, to end before it)
        if self.push(pos, fw, spot, push_ticks(away, most=most), tick, "hint", jump):
            s["pending"]["up"] = jump == "crouched"
            return True
        return False

    def mark_way_blocked(self):
        """Exhaust ordinary detours but leave the extra attempts over the shaft to round_block."""
        self.s["known_fails"], self.s["detours"] = FAILURE_LIMIT, DETOUR_LIMIT

    def after_jump(self, way, pos, tick, last):
        """Advance along the route after a successful jump or return to the previous waypoint for another run-up.
        Every twelfth failed jump with a run-up resets the failure count for jumps and marks the route
        as blocked. A successful jump leaves the jump failure count unchanged."""
        s = self.s
        if s["known_point"] >= len(way) or len(way[s["known_point"]]) <= 3:
            return
        if self.frame(pos)[2] > way[s["known_point"]][2] - 0.2 and self.away_from(way, pos) < 2.5:
            rest = way[s["known_point"] + 1:]
            s["known_point"] += 1 + (self.nearest_point(rest, pos) if rest else 0)
            s["known_fails"] = 0
            self.log("t%d up at %s: on from the known way's point %d" % (tick, self.where(pos), s["known_point"] + 1))
        elif last and last.get("up") and s["known_point"]:
            s["ups"] = s.get("ups", 0) + 1
            s["known_point"], s["known_fails"] = s["known_point"] - 1, 0
            if s["ups"] >= JUMP_MISS_LIMIT:
                s["ups"] = 0
                self.mark_way_blocked()

    def over_drop(self, way, pos, fw, tick):
        """Push the unit slowly on to the edge of a drop once it is right over the next place, the drop's foot.
        The pushes are short and slow, for a full one flies far past it. Return True while the unit makes them, ten
        at most, or is in the air already."""
        s, i = self.s, self.s["known_point"]
        if s.get("drops", 0) >= DROP_PUSH_LIMIT or not self.drops_to(way, i, pos) or self.away_from(way, pos) >= NEAR:
            return False
        height = self.frame(pos)[2]
        if height < way[i - 1][2] - 0.2:
            # (in the air, unless its height stays the same: then it stands on an edge that slopes)
            since, before = s.get("falls") or (tick, height)
            if abs(height - before) > 0.05 or since > tick:
                since = tick
            s["falls"] = since, height
            if tick - since < DROP_SETTLE_TICKS:
                return True
        start, end = self.unframe(way[i - 1]), self.unframe(way[i])
        far = max(flat(end, start), 0.01)
        s["drops"] = s.get("drops", 0) + 1
        self.log("t%d over the known way's point %d, at the foot of a drop, at %s: slowly on to the edge" % (
            tick, i + 1, self.where(pos)))
        self.push(pos, fw, (pos[0] + 0.2 * (end[0] - start[0]) / far, pos[1] + 0.2 * (end[1] - start[1]) / far),
                  DROP_PUSH_TICKS, tick, "hint", pace=0.5)
        s["pending"]["aim"] = True          # (a push this short counts as no failure)
        return True

    def off_the_way(self, way, pos, tick):
        """Begin the way again from its nearest place when the unit has come off the way's floor.
        Under or over the next place, do so at most 4 times, or 12 on a way with a jump, and then mark the way as
        blocked. Beside a stair and below it after a failed push, go back to one of the places before the next one,
        at most 4 times."""
        s = self.s
        if s["known_point"] < len(way) and self.away_from(way, pos) < NEAR and not self.level_with(way[s["known_point"]], pos):
            # (each fall from a landing takes one)
            limit = JUMP_RESTART_LIMIT if any(len(w) > 3 for w in way) else RESTART_LIMIT
            if s.get("known_restarts", 0) < limit:
                s["known_restarts"] = s.get("known_restarts", 0) + 1
                s["known_point"], s["known_fails"] = self.nearest_point(way, pos), 0
                self.log("t%d under or over the known way's point at %s: the way again from its point %d" % (
                    tick, self.where(pos), s["known_point"] + 1))
            else:
                self.mark_way_blocked()
        if 0 < s["known_point"] < len(way) and s["known_fails"] and s.get("foot", 0) < STAIR_RETRY_LIMIT and \
                self.off_side(way, s["known_point"], pos):
            at, s["foot"] = s["known_point"] + 1, s.get("foot", 0) + 1
            s["known_point"], s["known_fails"] = self.nearest_point(way[:s["known_point"]], pos), 0
            self.log("t%d beside and below the known way's point %d at %s: again from its point %d" % (
                tick, at, self.where(pos), s["known_point"] + 1))

    def reroute_if_stalled(self, goal, way, lines, pos, tick, last):
        """Track progress and return True if the walk rejoins a route at an earlier point or on another line.
        After four pushes without gaining more than 0.2, try to rejoin. If that fails, skip ahead up to
        three times per goal or mark the point blocked. Trying the route again after a search resets the skip count.
        Both skipping and marking the point blocked leave follow_way to continue this sample."""
        s, gain, away, here = self.s, self.s.get("known_gain"), self.away_from(way, pos), (goal, self.s["known_point"])
        if not gain or gain["at"] != here or away < gain["nearest"] - 0.2:
            s["known_gain"] = {"at": here, "nearest": away, "pushes": 0}
            return False
        if not counts_for_progress(last):
            return False
        gain["pushes"] += 1
        if gain["pushes"] < STALLED_PUSH_LIMIT:
            return False
        skips, rest = s.setdefault("known_skips", {}), way[s["known_point"] + 1:]
        s.pop("known_gain")
        if self.rejoin(lines, pos, tick, goal, away):
            return True
        if rest and skips.get(goal, 0) < SKIP_LIMIT:
            skips[goal] = skips.get(goal, 0) + 1
            at, s["known_fails"] = s["known_point"] + 1, 0
            s["known_point"] = at + self.nearest_point(rest, pos)
            self.log("t%d four pushes at the known way's point %d brought the unit no nearer than %.2f (at "
                     "%s): on from its point %d" % (
                tick, at, gain["nearest"], self.where(pos), s["known_point"] + 1))
        else:
            s["known_fails"] = FAILURE_LIMIT
        return False

    def round_block(self, goal, way, lines, pos, fw, tick, own):
        """Try to get around a blocked waypoint. Return True when the attempt uses this sample.
        First try to rejoin a route if the driver is using its own routes. On ordinary ground, try
        a step to the right, then one to the left, returning to the route after each step.
        Over the shaft, allow six attempts at a short step that ends on the floor. Alternate which
        side to try first, then try backward if neither side has footing. An attempt counts even
        when no direction has footing."""
        s, spot = self.s, self.unframe(way[self.s["known_point"]])
        away, done = self.away_from(way, pos), s.get("detours", 0)
        s["needs_room"] = tick              # (it may be another player)
        if own and self.rejoin(lines, pos, tick, goal, away):
            return True
        if self.in_shaft(pos) and done < SHAFT_DETOUR_LIMIT:
            s["detours"], s["known_fails"] = done + 1, 0
            on = heading(pos, spot)
            for turn in ((90, -90, 180), (-90, 90, 180))[s["detours"] % 2]:
                side = on + math.radians(turn)
                if self.footing(pos, side, 0.9):
                    self.log("t%d the known way to volume %s blocked before its point %d at %s, over the shaft: a step "
                             "%+d degrees" % (
                        tick, goal, s["known_point"] + 1, self.where(pos), turn))
                    self.push(pos, fw, project_step(pos, side, 0.8), 14, tick, "detour")
                    break
            return True
        if done >= DETOUR_LIMIT:
            return False
        s["detours"], s["known_fails"] = done + 1, 0
        ux, uy = (spot[0] - pos[0]) / (away or 1.0), (spot[1] - pos[1]) / (away or 1.0)
        side = 1.5 if s["detours"] == 1 else -3.0
        self.log("t%d the known way to volume %s blocked before its point %d at %s: a side step %s" % (
            tick, goal, s["known_point"] + 1, self.where(pos), "right" if side > 0 else "left"))
        self.push(pos, fw, (pos[0] + uy * side, pos[1] - ux * side), push_ticks(abs(side)), tick, "detour")
        return True

    def rejoin(self, lines, pos, tick, goal, away):
        """Return True when the walk resumes at an earlier waypoint or on another route.
        Allow up to three such changes per goal. The new waypoint's distance, including the height
        penalty and any penalty for earlier attempts, must be at least 0.5 less than the horizontal
        distance to the current waypoint. Penalize the current waypoint even if the attempt fails."""
        s = self.s
        if any(w is None for w in lines) or s.setdefault("rejoins", {}).get(goal, 0) >= REJOIN_LIMIT:
            return False
        bad = s.setdefault("rejoin_bad", [])
        bad.append(lines[s.get("known_line", 0)][s["known_point"]])
        at = [self.nearest_point(line, pos) for line in lines]
        far = [self.off_place(line[i], pos) + (100.0 if line[i] in bad else 0.0) for line, i in zip(lines, at)]
        n = far.index(min(far))
        if far[n] > away - 0.5 or n == s.get("known_line", 0) and at[n] >= s["known_point"]:
            return False                    # reroute_if_stalled handles skips ahead on the same line
        s["rejoins"][goal] = s["rejoins"].get(goal, 0) + 1
        self.log("t%d blocked before the known way's point %d at %s: on from point %d of its line %d, %.2f away" % (
            tick, s["known_point"] + 1, self.where(pos), at[n] + 1, n + 1, far[n]))
        s["known_line"], s["known_point"], s["known_fails"] = n, at[n], 0
        s.pop("known_gain", None)
        return True

    # ---- the unit against the way's places

    def away_from(self, way, pos):
        """How far the way's next place is, seen from above."""
        return flat(pos, self.unframe(way[self.s["known_point"]]))

    def level_with(self, w, pos):
        """Whether the unit is at the height of a way's place, where that has one."""
        return len(w) < 3 or abs(self.frame(pos)[2] - w[2]) < 0.6

    def near_enough(self, way):
        """How near the way's next place counts as come to: nearer for one that a jump begins at, where the run-up
        decides whether it is up, until eight short pushes have aimed at it."""
        i = self.s["known_point"]
        if i + 1 < len(way) and len(way[i + 1]) > 3 and self.s.get("aims", 0) < RUN_UP_AIM_LIMIT:
            return NEAR_JUMP
        return NEAR

    def nearest_point(self, way, pos):
        """Returns the index of the waypoint nearest pos, giving extra weight to differences in height.
        Penalizes jump landings so the unit normally approaches them from the preceding waypoint."""
        return min(range(len(way)), key=lambda k: self.off_place(way[k], pos) + (100.0 if len(way[k]) > 3 else 0.0))

    def off_place(self, w, pos):
        """How far a way's place w is from pos: flat, and 4 times its height's distance from the unit's."""
        return flat(pos, self.unframe(w)) + (4.0 * abs(self.frame(pos)[2] - w[2]) if len(w) > 2 else 0.0)

    def drops_to(self, way, i, pos):
        """Whether a way's place i is the foot of a drop that is part of the way (steeper than a ramp), with
        the unit still above it."""
        return 0 < i < len(way) and min(len(way[i - 1]), len(way[i])) > 2 and \
            min(self.frame(pos)[2], way[i - 1][2]) - way[i][2] >= 0.6 and \
                way[i - 1][2] - way[i][2] > 1.2 * flat(way[i - 1], way[i])

    def off_side(self, way, i, pos):
        """Whether the unit is more than 0.6 below the way's place i and more than 0.6 beside the line to it
        from the place before. Return False if the two places are less than 0.1 apart horizontally."""
        a, b, p = way[i - 1], way[i], self.frame(pos)
        long = flat(b, a)
        if len(b) < 3 or b[2] - p[2] <= 0.6 or long < 0.1:
            return False
        return abs((b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])) / long > 0.6
