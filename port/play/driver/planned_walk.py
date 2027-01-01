"""Plan and follow routes through the later levels while the game runs.

Start at later_go. It asks for a route, checks for the answer and follows the route one sample at a time.
later_blocked handles a route the unit cannot follow. later_ground gets the floor map.
later_footing checks for falls before some jumps, steps aside and moves in a fight."""
import collections
import math
import os

from driver import watches
from driver.geometry import DEEP, SPEED, TO_THE_RIM, bearing, between, box, center, flat, half_turn, heading, inside
from driver.enemies import SWARM
from driver.look import move_stick
from driver.steps import STEP_WIDE, project_step
from planner.client import Planner

ARRIVED = 0.3               # so near a place of the way counts as come to
RUN = 0.07                  # a unit's way in a tick at a run
OFF_THE_WAY, UNDER_IT = 2.5, 1.6            # replan if farther off the line or below its lower end
# ticks without progress before two jump attempts, two possible steps aside and giving up the way
JUMP_AFTER, JUMP_AGAIN_AFTER, ASIDE_AFTER, GIVEN_UP_AFTER = 35, 75, 110, 200
NO_PLAN_AFTER = 240.0       # seconds after which a question to the planner is asked again
CARRIED_OFF = 1.0           # and so far from where it was asked, for the answer leads back there
BESIDE = 0.25               # floor so near a place is right beside it
LOOK_AHEAD = 2.0            # how much of a straight line is looked at for a fall: the map reaches no farther for certain
# The map can draw the outside of a platform or a bridge like a wall that a unit then goes through.
# Check RIM cells after the first wall cell for a drop that a blow could send the unit over.
RIM = 10
# times a goal sends the unit back to its checkpoint, and ticks a way that was shut counts toward that
SENT_BACK, SENT_BACK_FOR = 2, 1500
WayPlace = collections.namedtuple("WayPlace", "x y z how")     # how to come there: "walk", "jump", "drop" or "carried"
# how near the unit has come to the way's place of that number, and when
Nearest = collections.namedtuple("Nearest", "point away tick")


class PlannedWalk:
    """s["later_way"] is the way asked for or followed: "key" its target, "st" the structure it was planned in,
    "aim" the place it leads to, "way" its places as WayPlace, None before the answer, "end" how the plan ends
    (Floors.answer in planner/floors.py), "i" the place gone to now, "best" the Nearest so far, "until" the tick a jump
    or a step aside is over, "shut" the tick the way proved shut.

    "t" is the tick of the last sample. "ask" is the question to the planner, and "asked", "asked_at" and "asked_from"
    are the second, the tick and the place it was asked at.
    "got" is the tick of the last progress. The tick in "best" can be later: it moves on while the walk waits for a
    turn of the view. "tried" counts jump attempts after JUMP_AFTER ticks and attempts to step aside
    since the last progress. An attempt counts even if the footing check stops it.
    "off" is the distance from the line to the next place. "along" is the fraction of that line covered.
    "over" counts samples near a walk or jump point but well above or below it. The count carries over
    from one point to the next on the same route.
    "straight" is the tick the last steps straight to the aim began, "near" the question about the machines near a
    shut way, and "hop" is True once a hop was tried there."""

    # ---- the plan

    def later_planner(self, tick):
        """The planner for the game folder or disc image, or None without a data path."""
        s, folder = self.s, os.environ.get("HALO2_PORT_DRIVE_D")
        if s.get("planner") is None and folder:
            s["planner"] = Planner(folder, s["later"])
        elif s.get("planner") is None and not s.get("no_planner"):
            s["no_planner"] = True
            self.log("t%d no way can be planned: HALO2_PORT_DRIVE_D is not set" % tick)
        return s.get("planner")

    def later_go(self, seconds, tick, reads, pos, fw, key, to):
        """The walk over the planned way to a volume or a place: asked for, then followed sample by sample."""
        s = self.s
        if not self.later_planner(tick):
            return
        structure = reads.get(watches.STRUCTURE)
        structure = structure & 0xffff if isinstance(structure, int) else 0
        w = s.get("later_way")
        if not w or w["key"] != key or w["st"] != structure or w["t"] > tick + 2:
            self.ask_way(seconds, tick, reads, pos, key, to, structure)
            return
        w["t"] = tick
        if w["way"] is None and not self.way_planned(seconds, tick, pos, w):
            return
        if w["end"] == "no floor":
            self.no_floor(seconds, tick, reads, pos, w)
        elif w.get("until") is None or tick >= w["until"]:         # (a jump goes on to its end)
            self.later_follow(seconds, tick, pos, fw, key, w)

    def ask_way(self, seconds, tick, reads, pos, key, to, structure):
        """Asks the planner for a route from the unit to its goal. Passing near people normally costs more.
        On some retries it ignores people, rules out jumps and allows deeper drops. A comrade can block a control,
        and the floors may give no warning of an obstacle overhead."""
        s, third = self.s, self.s.get("later_blocks", {}).get(key, 0) % 3 == 2
        people = [] if third else [list(a.place) for a in s.get("actors") or () if a.squad != SWARM and
                                   0.8 < math.dist(a.place, pos) < 15.0 and key != ("foe", a.record)]
        volume = box(reads, to["volume"]) if "volume" in to else None
        aim = center(volume) if volume else to.get("point")
        question = dict(to, at=pos, structure=structure,
                        held=s.setdefault("later_held", {}).get((key, structure), []) + people,
                        kill=[n for n, b in s.get("kill") or () if not inside(pos, b)],
                        switches=self.later_switches(structure, reads, pos, aim, key),
                        **({"no_jumps": True} if third else {}))
        if third:
            question.pop("most_drop", None)
        s["later_way"] = {"aim": aim, "key": key, "st": structure, "t": tick, "ask": s["planner"].ask(**question),
                          "asked": seconds, "asked_at": tick, "asked_from": pos, "way": None}
        self.later_stop()

    def way_planned(self, seconds, tick, pos, w):
        """Read the planner's answer into w and return True when the caller can handle it this sample.
        Return False while waiting. Discard the request if it times out or the answer arrives after
        the unit moves too far from the starting point, as a car can carry it away.
        If the planner again finds no floor for the same goal and structure, keep the answer but
        return False. The caller handles it on the next sample."""
        s, key, structure = self.s, w["key"], w["st"]
        got = s["planner"].got(w["ask"])
        if got is not None and flat(pos, w["asked_from"]) > CARRIED_OFF:
            s.pop("later_way")
            return False
        if got is None:
            if seconds - w["asked"] > NO_PLAN_AFTER:
                s.pop("later_way")
            return False
        w.update(way=[WayPlace(*p) for p in got["way"]], end=got["end"], i=1 if len(got["way"]) > 1 else 0,
                 best=None, tried=0)
        if w["end"] == "no floor" and s.get("no_floor") == (key, structure):
            return False
        s["no_floor"] = (key, structure) if w["end"] == "no floor" else None
        self.log(
            "%.1f s t%d: the way to %s: %d places, %.0f long, %s%s, planned in %.1f s, from %s in structure %d%s" % (
            seconds, tick, "one at %s" % self.where(w["aim"]) if isinstance(key, tuple) and w["aim"] else key,
            len(w["way"]),
            sum(math.dist(a[:3], b[:3]) for a, b in zip(w["way"], w["way"][1:])), w["end"],
            " to volume %s" % got["to"] if got.get("to") is not None and w["end"] != "there" else "",
            seconds - w["asked"], self.where(pos), structure,
            " (%s)" % got["why"] if got.get("why") else ""))
        s["planner"].ahead([b for _, a, b in self.later_level()["switches"] if a == structure])
        return True

    def no_floor(self, seconds, tick, reads, pos, w):
        """Retry the route when the planner finds no floor under the unit.
        The unit may be in the air or a scene may hold it there. If it stays within half a unit
        of the same spot for more than 900 ticks, try the last checkpoint. This can happen beside
        a ship or a wreck with no way out.
        Restart the timer after a gap of more than 200 ticks, during a scene or for a "foe" route,
        as the unit may be waiting on a car."""
        s, at = self.s, self.s.get("floorless")
        if not at or at[1] > tick or math.dist(at[0], pos) > 0.5 or tick - at[2] > 200 or self.scene_plays(reads) or \
                is_foe(w["key"]):
            s["floorless"] = pos, tick, tick
        elif tick - at[1] > 900:
            s.pop("floorless")
            self.log(
                "%.1f s t%d: 900 ticks at %s, where there is no floor: back to the checkpoint by the pause screen" % (
                    seconds, tick, self.where(pos)))
            self.back_to_checkpoint(seconds)
        else:
            s["floorless"] = (*at[:2], tick)
        if tick - w["asked_at"] > 90:
            s["later_way"] = None

    def later_switches(self, structure, reads, pos, aim, key):
        """The volumes in which the level goes over from a structure to another, the best first: near the
        unit and near what it is after, better to a structure it has not seen and away from where it went
        over before for this same goal."""
        s, was = self.s, self.s.get("later_structures")
        if was is None or was[-1] != structure:
            if was:
                s["later_turns"] = [(goal, at) for goal, at in s.get("later_turns", []) if goal == key] + [(key, pos)]
            s["later_structures"] = was = [x for x in was or [] if x != structure] + [structure]
        got = []
        for n, a, b in self.later_level()["switches"]:
            if a != structure:
                continue
            volume = box(reads, n)
            at = center(volume) if volume else pos
            turned = sum(1 for goal, place in s.get("later_turns", ()) if goal == key and math.dist(place, at) < 12.0)
            got.append((math.dist(pos, at) + math.dist(at, aim or at) + (15.0 if b in was else 0.0) + 40.0 * turned, n))
        return [n for _, n in sorted(got)]

    # ---- along it

    def later_follow(self, seconds, tick, pos, fw, key, w):
        """One sample of the walk along the way."""
        s, way = self.s, w["way"]
        self.pass_places(pos, w)
        if w["i"] >= len(way):
            self.way_done(seconds, tick, pos, fw, key, w)
            return
        to, before = way[w["i"]], way[w["i"] - 1] if w["i"] else pos
        d = flat(pos, to)
        if w["best"] is None or w["best"].point < w["i"] or d < w["best"].away - 0.2:
            w.update(best=Nearest(w["i"], d, tick), tried=0, got=tick)
        held = tick - w["best"].tick
        if self.left_the_way(tick, pos, key, w, before, to):
            if self.fell(pos, before, to):
                at = between(before, to, w["along"])
                self.log("t%d fell off the way to %s, %.1f down, at %s: the next one goes round it" % (
                    tick, key, at[2] - pos[2], self.where(at)))
                self.keep_held(key, w, at)
            s["later_way"] = None
        elif held >= GIVEN_UP_AFTER:
            self.later_blocked(seconds, tick, pos, fw, key, w, "held before place %d of %d" % (w["i"] + 1, len(way)))
        elif to.how == "carried":
            # (stood in until it has carried the unit up, and then out of it)
            aim = before if pos[2] < to[2] - 0.4 else to
            if flat(pos, aim) > 0.12:
                self.step_to(pos, fw, aim, 8, tick, pace=0.7)
            s["later_moves"] = True
        else:
            jump = to.how == "jump" and d < 1.7 or held >= JUMP_AFTER and w["tried"] == 0 or held >= JUMP_AGAIN_AFTER and \
                    w["tried"] == 1
            aside = held >= ASIDE_AFTER and w["tried"] in (2, 3)
            if (jump or aside) and tick < s.get("later_turn_ends", 0) < tick + 60:
                self.later_stop()           # (the stick is taken from the view on: once that stands still)
            elif jump:
                self.way_jump(tick, pos, fw, w, to, held)
            elif aside:
                self.way_aside(tick, pos, fw, w, to)
            else:
                self.walk_along(tick, pos, fw, w, before, to)

    @staticmethod
    def pass_places(pos, w):
        """On past every place of the way that is within reach, or just behind."""
        way = w["way"]
        while w["i"] < len(way) and abs(pos[2] - way[w["i"]][2]) < 1.0:
            p, q = way[w["i"]], way[w["i"] - 1] if w["i"] else pos
            far = flat(pos, p)
            if far >= ARRIVED and not (far < 0.6 and (p[0] - q[0]) * (pos[0] - p[0]) +
                                       (p[1] - q[1]) * (pos[1] - p[1]) > 0.0):
                return
            w["i"] += 1

    @staticmethod
    def fell(pos, a, b):
        """Whether the unit is more than UNDER_IT below the lower of places a and b."""
        return pos[2] < min(a[2], b[2]) - UNDER_IT

    def left_the_way(self, tick, pos, key, w, a, b):
        """Whether the unit has left the line from place a to place b: a fight's steps, a fall, somebody's push; or
        stands on another floor over or under b, carried there or fallen, which it would go round for good.
        Sets w["along"], the unit's share of that line from 0 to 1, and w["off"], how far beside the line it is."""
        # Unlike a road, a planned step can be almost vertical. Give its horizontal length a minimum
        # and stop at the endpoint even if the unit has gone past it.
        dx, dy = b[0] - a[0], b[1] - a[1]
        length = max(flat(a, b), 1e-6)
        along = ((pos[0] - a[0]) * dx + (pos[1] - a[1]) * dy) / length ** 2
        t = w["along"] = max(0.0, min(1.0, along))
        w["off"] = flat(between(a, b, t), pos)
        if w["off"] > OFF_THE_WAY or self.fell(pos, a, b):
            return True
        if flat(pos, b) < 0.8 and abs(pos[2] - b[2]) > 1.2 and b.how in ("walk", "jump"):
            w["over"] = w.get("over", 0) + 1
            if w["over"] >= 12:
                self.log("t%d %.1f %s place %d of the way to %s: planned again from %s" % (
                    tick, abs(pos[2] - b[2]), "above" if pos[2] > b[2] else "below", w["i"] + 1, key, self.where(pos)))
                return True
        return False

    def way_done(self, seconds, tick, pos, fw, key, w):
        """At the way's end, and not where it was to lead, try the last steps straight on, a hop at the end of
        a very short route or another plan. A car, lift or bridge may be missing from the structure's floors."""
        way = w["way"]
        # (skip the straight approach for "foe" routes, since an enemy on an incoming ship may be over water)
        aim = None if is_foe(key) else w["aim"]
        if w["end"] == "near" and aim and 0.6 < flat(pos, aim) < 9.0 and abs(pos[2] - aim[2]) < 3.5 and \
                tick - w.setdefault("straight", tick) < 300:
            self.step_to(pos, fw, aim, 10, tick)
        elif w["end"] == "near" or not way:
            self.later_blocked(seconds, tick, pos, fw, key, w, "the floors go no nearer")
        elif (len(way) == 1 or len(way) == 2 and flat(way[0], way[1]) < 0.6) and not w.get("until"):
            self.step_to(pos, fw, (pos[0] + fw[0], pos[1] + fw[1], pos[2]), 4, tick, jump="crouched")
            w["until"] = tick + 100
        else:
            self.s["later_way"] = None

    def way_jump(self, tick, pos, fw, w, to, held):
        """A jump toward the next place, that the way asks for or that something held the unit for. Where the way itself
        goes down behind a rim, a jump to the rim could end on it or before it. Unless the next place calls
        for a jump, aim for a drop at that place or the following one if it is less than 2.0 away horizontally
        from the next place."""
        w["tried"] += held >= JUMP_AFTER
        down = next((q for q in w["way"][w["i"]:w["i"] + 2] if q.how == "drop" and flat(q, to) < 2.0), None)
        if to.how != "jump" and not down and not self.later_safe(pos, to, 1.2):
            return
        aim, more = (down, 10) if down and to.how != "jump" else (to, 4)
        self.step_to(pos, fw, aim, max(14, int(flat(pos, aim) / SPEED) + more), tick, jump="crouched")
        w["until"] = tick + 40

    def way_aside(self, tick, pos, fw, w, to):
        """A step to the one side, then a longer one to the other."""
        w["tried"] += 1
        d = max(flat(pos, to), 0.01)
        ux, uy = (to[0] - pos[0]) / d, (to[1] - pos[1]) / d
        side, ticks = (1.0, 14) if w["tried"] == 3 else (-2.0, 26)
        aside = pos[0] - uy * side, pos[1] + ux * side, pos[2]
        if self.later_safe(pos, aside, abs(side)):
            self.step_to(pos, fw, aside, ticks, tick)
            w["until"] = tick + ticks + 2

    def walk_along(self, tick, pos, fw, w, before, to):
        """Toward the next place, the stick made again at every sample, and the view the way the walk goes. From beside
        the way back onto it first: it may lead round a shaft."""
        s, way, ahead, d = self.s, w["way"], to, flat(pos, to)
        if w["off"] > 0.25 and w["i"] and to.how == "walk":
            ahead = between(before, to, min(1.0, w["along"] + 1.2 / max(flat(before, to), 1e-6)))
        pace = 0.5 if self.deep_drop(pos, w) else 1.0
        ticks = max(8, min(40, int(d / SPEED / pace) + 2))
        off = heading(pos, ahead) - math.atan2(fw[1], fw[0])
        stick, turn = "+0 stick left %.3f %.3f" % move_stick(-math.sin(off) * pace, math.cos(off) * pace), 0
        look = ["+0 stick right 0 0"]       # (the last sample's turn too, whose own end is dropped)
        yaw, pitch = s.get("view") or self.view(fw)
        view_to = ahead if ahead is not to else way[min(w["i"] + 1, len(way) - 1)] if d < 1.5 else to
        side = half_turn(bearing(pos, view_to) - yaw)
        if abs(side) > 12.0 or abs(pitch) > 12.0:
            line, turn = self.turn_by(max(-60.0, min(60.0, side)), max(-30.0, min(30.0, -pitch)), tick, yaw, pitch)
            s.pop("turn")
            turn = max(1, min(turn, ticks))
            look = [line, "+%dt stick right 0 0" % turn]
            s["later_turned"], s["later_turn_ends"] = s.get("later_turned", 0) + 1 if abs(side) > 25.0 else 0, \
                    tick + turn + 5
            if 1 <= s["later_turned"] <= 12:
                stick = "+0 stick left 0 0"         # (a walk through a wide turn bends off the way)
                if tick - w["got"] < 400:
                    w["best"] = w["best"]._replace(tick=tick)              # (nothing holds it: it waits)
        self.send(["+0 drop", stick] + look + ["+%dt stick left 0 0" % max(ticks - turn, 1)])
        s["later_moves"] = True

    @staticmethod
    def deep_drop(pos, w):
        """Whether the unit is near the rim of a deep drop to the current or next waypoint, seen from above."""
        way = w["way"]
        return any(0 < i < len(way) and way[i].how == "drop" and way[i - 1][2] - way[i][2] > DEEP and
                   flat(pos, way[i - 1]) < TO_THE_RIM for i in (w["i"], w["i"] + 1))

    # ---- where it is shut

    def later_blocked(self, seconds, tick, pos, fw, key, w, why):
        """Ask about nearby machines when the way is shut. Wait before replanning unless the route
        uses a "foe" key. Repeated blocks can send the unit back to the checkpoint."""
        s, way = self.s, w["way"]
        to = way[min(w["i"], len(way) - 1)] if way else pos + ("walk",)
        if not w.get("shut"):
            w["shut"], blocks = tick, s.setdefault("later_blocks", {})
            blocks[key] = blocks.get(key, 0) + 1
            w["near"] = s["planner"].ask(machines=pos, reach=5.0)
            self.log("%.1f s t%d: to %s, %s, at %s toward %s (%d times on this goal)" % (
                seconds, tick, key, why, self.where(pos), self.where(to[:3]), blocks[key]))
            self.later_stop()
        self.tell_machines(tick, w)
        times, foe = s["later_blocks"][key], is_foe(key)
        if w["end"] == "near" and not foe and w["aim"] and times > 1 and not w.get("hop") and tick - w["shut"] >= 20:
            w["hop"] = True
            self.hop_off(tick, pos, fw, w["aim"], times)
        # Check for a return to the checkpoint when the route first proves blocked.
        if not foe and tick == w["shut"] and self.no_way_out(tick, pos, key, w) and \
                self.sent_back(seconds, tick, pos, key, "ten times without a way on"):
            s["later_blocks"][key] = 0
            s.pop("later_pit")
        elif foe or tick - w["shut"] > (60 if times % 3 else 300):
            self.hold_place(pos, key, w, to)
            if foe and times % 3 == 0:      # (set this target aside every third time)
                _, record = key
                s.setdefault("later_left", {})[record] = tick
            s["later_way"] = None

    def tell_machines(self, tick, w):
        """The planner's answer on what stands near, to the log."""
        got = self.s["planner"].got(w["near"]) if w.get("near") else None
        if got:
            w["near"] = None
            near = ["%d (object %d) %.1f away" % (n, what, far) for far, n, what, *_ in got.get("machines") or ()]
            self.log("t%d machines near: %s" % (tick, "; ".join(near) or "none"))

    def hop_off(self, tick, pos, fw, aim, times):
        """On a rim or a wreck beside the floor that leads on: a hop toward the goal, but into no fall. From the fifth
        time on, a quarter turn more each time, for in a crack beside the floor the goal's side is a wall."""
        way = heading(pos, aim) + (math.radians(90.0 * (times % 4)) if times > 4 else 0.0)
        to = pos[0] + math.cos(way), pos[1] + math.sin(way), pos[2]
        if self.later_safe(pos, to, 1.2):
            self.step_to(pos, fw, to, 14, tick, jump="crouched")

    def no_way_out(self, tick, pos, key, w):
        """Count this blocked route and return True if the driver should try the last checkpoint.
        Count failures near the same spot across goals. Separately count failures for this goal
        anywhere in the last SENT_BACK_FOR ticks.
        If the route ends "near", require ten nearby failures and five recent ones for this goal.
        Otherwise require six nearby and five recent failures, or eight recent failures for this goal alone."""
        s, near, (pit, shut) = self.s, w["end"] == "near", self.s.get("later_pit") or (pos, 0)
        pit, shut = s["later_pit"] = (pit, shut + 1) if math.dist(pit, pos) <= 3.0 else (pos, 1)
        s["later_shut_ways"] = [(k, t) for k, t in s.get("later_shut_ways", ()) if 0 <= tick - t < SENT_BACK_FOR] + [(key, tick)]
        late = sum(k == key for k, _ in s["later_shut_ways"])
        return shut >= (10 if near else 6) and late >= 5 or not near and late >= 8

    def sent_back(self, seconds, tick, pos, key, why):
        """Back to the last checkpoint by the pause screen, SENT_BACK times for a goal at most. True when it
        goes."""
        times = self.s.setdefault("sent_back", {})
        if times.get(key, 0) >= SENT_BACK:
            return False
        times[key] = times.get(key, 0) + 1
        self.log("%.1f s t%d: %s, at %s: back to the checkpoint by the pause screen (%d)" % (
            seconds, tick, why, self.where(pos), times[key]))
        self.s["later_way"] = None
        self.back_to_checkpoint(seconds)
        return True

    def hold_place(self, pos, key, w, to):
        """Keep the place just ahead of the unit as shut for the next plans.
        Skip it if the route ends "near" and the point being approached is within 1.0 horizontally."""
        d = max(flat(pos, to), 0.01)
        step = min(0.6, d)
        if w["end"] != "near" or d > 1.0:
            self.keep_held(key, w, [pos[0] + step * (to[0] - pos[0]) / d, pos[1] + step * (to[1] - pos[1]) / d, pos[2]])

    def keep_held(self, key, w, place):
        """Keep a place that the goal's next plans go round where they can, in s["later_held"]. The ninth place empties
        the list."""
        held = self.s.setdefault("later_held", {}).setdefault((key, w["st"]), [])
        held.append(place)
        if len(held) > 8:
            del held[:]

    # ---- the floor round the unit

    def later_ground(self, tick, reads, pos):
        """The floor round the unit, asked for again as it goes on, in s["ground"]."""
        s = self.s
        if pos is None or "goal" not in s or str(self.goal).startswith("over") or not self.later_planner(tick):
            return
        if s.get("ground_asked"):
            got = s["planner"].got(s["ground_asked"])
            if got is not None:
                s["ground"], s["ground_asked"] = got.get("ground"), None
        g, structure = s.get("ground"), reads.get(watches.STRUCTURE)
        if not s.get("ground_asked") and isinstance(structure, int) and (g is None or flat(g["at"], pos) > 1.5 or
                                                                         abs(g["at"][2] - pos[2]) > 0.5):
            s["ground_asked"] = s["planner"].ask(ground=[round(v, 2) for v in pos], structure=structure & 0xffff)

    def later_footing(self, pos, way, reach):
        """Return True if the unit can try a step in direction way without walking into a fall.
        Check the line and points two cells to either side up to 0.5 past its end. A wall ends the check and
        allows the step unless it marks a floor's rim. Reject the step if a fall comes before any floor
        in the next RIM cells. Without a current floor map, check the trail at STEP_WIDE.
        On a car, allow a step within about 18 degrees of the way to its centerline from at least half a step away.
        The floor map does not show where the car ends."""
        if self.middle_line():
            back = self.back_to_middle(pos)
            return flat(pos, back) >= reach / 2 and math.cos(way - heading(pos, back)) > 0.95
        g = self.ground_near(pos)
        if g is None:
            return self.has_trail_footing(project_step(pos, way, STEP_WIDE))
        size = g["size"]

        def ground(along, aside):
            return floor_letter(g, pos[0] + along * math.cos(way) - aside * math.sin(way),
                                pos[1] + along * math.sin(way) + aside * math.cos(way))
        cells = 1
        while cells * size <= reach + 0.5:
            on_line = ground(cells * size, 0.0)
            if on_line == "#":
                return not falls_off(ground((cells + n) * size, 0.0) for n in range(1, RIM + 1))
            if "o" in (on_line, ground(cells * size, 2 * size), ground(cells * size, -2 * size)):
                return False
            cells += 1
        return True

    def ground_near(self, pos):
        """The map of the floor round the unit, or None where the one there is was drawn for another place."""
        g = self.s.get("ground")
        return g if g and flat(g["at"], pos) <= 3.0 and abs(g["at"][2] - pos[2]) <= 0.7 else None

    def on_known_floor(self, pos):
        """Whether the map has floor under a place or right beside it, as at a rim."""
        g = self.ground_near(pos)
        return bool(g) and any(floor_letter(g, pos[0] + x, pos[1] + y) == "." for x in (0.0, -BESIDE, BESIDE)
                               for y in (0.0, -BESIDE, BESIDE))

    def later_room(self, pos, way, most):
        """How far the floor goes on from a place before a fall, up to MOST.
        Return MOST at a wall or without a floor map. If the wall marks a rim, return the distance to it."""
        g = self.ground_near(pos)
        if g is None:
            return most
        letters = [floor_letter(g, pos[0] + n * g["size"] * math.cos(way), pos[1] + n * g["size"] * math.sin(way))
                   for n in range(int(most / g["size"]) + RIM + 1)]
        for n, letter in enumerate(letters[:-RIM]):
            if letter == "o" or letter == "#" and falls_off(letters[n + 1:n + 1 + RIM]):
                return n * g["size"]
            if letter == "#":
                break
        return most

    def fall_between(self, pos, to):
        """Whether the straight line to a place leads over a fall. It tells of the first LOOK_AHEAD of it at the most, and of
        nothing where the map is missing or marks a fall under the unit, as on a lift or a car."""
        g = self.ground_near(pos)
        if g is None or floor_letter(g, *pos[:2]) == "o":
            return False
        way, far = heading(pos, to), min(flat(pos, to), LOOK_AHEAD)
        return any(floor_letter(g, pos[0] + n * g["size"] * math.cos(way), pos[1] + n * g["size"] * math.sin(way)) == "o"
                   for n in range(1, int(far / g["size"]) + 1))

    def later_safe(self, pos, to, reach):
        """Whether a jump or a step aside toward a place may be tried from here."""
        return self.later_footing(pos, heading(pos, to), reach)


def falls_off(behind):
    """Return True if the cells after the first wall cell show a fall ('o') before any floor ('.')."""
    return next((letter for letter in behind if letter != "#"), "#") == "o"


def floor_letter(ground, x, y):
    """The letter that a map of the floor has at a place: # a wall or a narrow gap, o a fall, which is also what lies outside
    the map."""
    rows, i, j = ground["rows"], int((y - ground["corner"][1]) // ground["size"]), int((x - ground["corner"][0]) // ground["size"])
    return rows[i][j] if 0 <= i < len(rows) and 0 <= j < len(rows[i]) else "o"


def is_foe(key):
    """Whether the route uses a "foe" key, also used for weapons in port/winplay."""
    return isinstance(key, tuple) and key[0] == "foe"
