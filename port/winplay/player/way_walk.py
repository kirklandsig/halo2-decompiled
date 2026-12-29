"""port/winplay/player/way_walk.py: steer the unit along the way chosen in walking.py or plans.py.

follow_way() checks progress, handles missed places and obstacles, and decides whether to wait or move.
One push can cover several legs. K is the current way, stored in self.current_way.
The field list in walking.py describes its positions, progress counters and report.
The zero-based index "at" selects the next place. Without "hows", every leg is a walk.
Each entry in "runs" selects a walk (False), a run (True) or a dash ("dash")."""

import collections
import math

from winplay.geometry import angle_change, angles, bearing, flat, off_leg
from winplay.player.common import (
    DASH_READS, LEVEL_FIGHT_RANGE, LEVEL_SEARCH_READS, LEVEL_SHIELD_FULL, LEVEL_SHIELD_LOW, LEVEL_TRACK_GAP, STUCK_DROP,
    THING_ROUND, THINGS_KEPT, WARY_READS, WAY_AT, WAY_FAR, WAY_HIGH, WAY_HOPS, WAY_JOIN, WAY_JUMP, WAY_LEAP_RUN, WAY_STUCK)
from winplay.player.pushes import reads_for, toward
from winplay.player.steering import RATE_WALKS
from winplay.player.way_files import way_name

WAY_OVER = 1.0                  # a unit up to this much over a place stands on a thing that lies there, and is at the place
WAY_ON = 0.45                   # how near a leg (flat) the unit counts as past its first place
WAY_ON_FRACTION = 0.15          # the unit must be past this fraction of the leg to count as past its start
WAY_FLUNG = 8.0                 # the shove check requires both ends of the leg to be farther away than this
WAY_REACH = 6.0                 # a way is joined from no farther than this. A unit far below its leg, with no place of the
                                # way this near at its own height, counts as dropped off
STUCK_UNDER = 3                 # the checks in a row that must find the unit dropped off before the way ends
WAY_FAILS, WAY_TRIES = 3, 8     # consecutive failed pushes or total tries at one place before recovery
WAY_BACKS = 3                   # the steps back a place before a way of the file is left; a planned leg allows none
WAY_FALLS = 4                   # the times a unit that fell off the way joins it again further back
WAY_AHEAD = 2.0                 # If the nearest later waypoint is farther than this after a fall,
                                # the unit can return to an earlier one within the WAY_FALLS limit if it is closer.
LANDED = 0.6                    # check for landing within this fraction of the leg's length from its end
# While the height changes by at least this much per check, wait again. The last two values are seconds and retries.
WAY_LEAP_CHANGE, WAY_LEAP_WAIT, WAY_LEAP_WAITS = 0.15, 0.4, 5
WAY_LEAPS = 8                   # a jump that was not up is made again so often from its run-up
CROUCH, CROUCH_REACH = 8, 8     # the crouch button's hold in a crouched jump, the push's least reads
# At the run-up, compare the distance to the landing with the length of the jump leg.
# Allow UNDER less or OVER more. PUSHES limits the adjustments and SHARE is the minimum stick deflection.
RUN_UP_UNDER, RUN_UP_OVER, RUN_UP_PUSHES, RUN_UP_SHARE = 0.15, 0.1, 8, 0.4
EDGE_READS = 6                  # near edges, cap the first walking leg of a push on a planned way,
                                # including any file route it rejoins
RUN_READS, RUN_LEVEL = 20, 0.35     # a push over several places: so long at most, between places no further apart in height
DASH_PARTIAL_MIN = 3            # reads left in a dash to start a leg that will not fit in full
RUN_REST = 30.0                 # maximum seconds to wait for a full shield before a run
REST_FALL = 0.05                # a larger drop from the best combined health and shield reading signals a hit and ends the wait
CALM_FAR, CALM_OLD, CALM_WHOLE = 14.0, 3.0, 1.0     # no eligible enemy this near, vital signs this recent,
                                                    # and at least this much health and shield combined
HELD_AHEAD = 0.4                # what held the unit is taken to stand this far before it
THINGS_TOLD = 4                 # the things on a leg that a row names

# One push at a way's next place: the reads the stick is over, how far over, whether the unit jumps, and crouched, and after a
# run of how many reads
Stride = collections.namedtuple("Stride", "reads share jump crouched leap")


def stride_steps(want, s):
    """The pad's lines for the Stride S, WANT degrees off the view."""
    steps, after = [("stick", ["left"] + toward(want, s.share))], s.reads
    if s.jump:
        steps.append(("press", ["a-button", "%dr" % WAY_JUMP], "+%dr" % (s.leap or 1)))
        after -= s.leap or 1
    if s.crouched:
        steps.append(("press", ["left-thumb", "%dr" % CROUCH], "+%dr" % WAY_JUMP))
        after -= WAY_JUMP
    return steps + [("stick", ["left", "0", "0"], "+%dr" % after)]


def stride_words(s):
    """What a row says of the Stride S besides its reads."""
    return ", with a crouched jump" if s.crouched else ", a run of %d and a jump" % s.leap if s.leap else \
        ", with a jump" if s.jump else ""


def first_file_index(way):
    """Return the first index from the way file, or the route length for an entirely planned way."""
    return way.get("file from", len(way["places"]) if way.get("planned") else 0)


def way_marks(way, start, new_start, *, keep_before=False):
    """Move the instructions on WAY's places from START onward to begin at NEW_START.
    A retreat inserts places and keeps earlier marks. A detour replaces the earlier places."""
    def moved(j):
        return j + new_start - start if j >= start else j

    marks = {}
    if way.get("rests"):
        marks["rests"] = {moved(j) for j in way["rests"] if keep_before or j >= start}
    for name in ("presses", "leap run"):
        if way.get(name):
            marks[name] = {moved(j): value for j, value in way[name].items() if keep_before or j >= start}
    if keep_before:
        # Inserting places also moves the walk's saved indices and leap retries.
        for name in ("file from", "stay at", "press back", "landed"):
            if way.get(name) is not None:
                marks[name] = moved(way[name])
        if way.get("leaps"):
            marks["leaps"] = {moved(j): count for j, count in way["leaps"].items()}
    return marks


def is_planned_leg(way, index):
    """Return True for a leg the planner supplied before the file route resumes."""
    return bool(way.get("planned")) and index < first_file_index(way)


def lower_end_height(places, at):
    """Return the lower height of the leg ending at AT, using the first place alone at the start."""
    return min(places[max(0, at - 1)][2], places[at][2])


def at_waypoint_height(u, place):
    """Return True if U is at PLACE's height, allowing extra height for standing on an object."""
    return -WAY_HIGH <= u[2] - place[2] <= WAY_OVER


def places_at_height(u, places, indices=None):
    """Yield (horizontal distance, index) for waypoints within WAY_HIGH of the unit, optionally restricted to INDICES.
    When looking for a place to join, use the same height tolerance above and below the unit."""
    for j in range(len(places)) if indices is None else indices:
        if abs(u[2] - places[j][2]) <= WAY_HIGH:
            yield flat(u, places[j]), j


def nearest_place(candidates):
    """Return the shortest distance and earliest index, or (infinity, None) if there are no candidates."""
    return min(candidates, default=(math.inf, None))


def nearby_places(u, places):
    """Return (horizontal distance, index) pairs for places the unit at U can rejoin."""
    return [(away, j) for away, j in places_at_height(u, places) if away <= WAY_JOIN]


def rejoin_way(k, candidates):
    """Reset the walk at the nearest waypoint and return True if it is within reach."""
    away, at = nearest_place(candidates)
    if away <= WAY_JOIN:
        k["at"], k["fails"], k["backs"] = at, 0, 0
        k["note"]["rejoined"] = k["note"].get("rejoined", 0) + 1
        return True
    return False


class WayWalk:
    """Steer the unit along the current way, one push of the stick at a time."""

    def follow_way(self, view, pad, now, second, r):
        """Follow the way for one turn. Return True when the caller should do nothing more this turn.
        Return False when the way ends and the caller can try another action.
        An ambush timeout ends the way but returns True."""
        if self.ambush_step(view, pad, now, second, r) or self.press_step(view, pad, now, second, r):
            return True
        k, u = self.current_way, r["unit center"]
        self.note_ride(u, second)
        ride = self.riding(u, second)
        if self.in_the_air(k, u, second, r):
            return True
        moved_on = self.take_reached(k, u, ride, second, r)
        if k["at"] >= len(k["places"]):
            self.end_way("walked to its end", second, r)
            return False
        if self.pushed_off(k, u, second, r):
            return False
        if self.tries_here(k) >= WAY_TRIES:
            k["fails"] = max(k["fails"], WAY_FAILS)
        if not ride:
            self.off_height(k, u, moved_on, second, r)
        if self.dropped_off(k, u, ride, second, r):
            return False
        if not moved_on and k["fails"] >= WAY_FAILS:
            going = self.gained_nothing(k, u, second, r)
            if going is not None:
                return going
        if self.rest_here(k, second, r) or self.wait_to_run(view, pad, now, second, r) or \
                self.stay_step(view, pad, now, second, r):
            return True
        goal = k["places"][k["at"]]
        shut = self.door_ahead(u, goal)
        if shut is not None and self.script_only.get(shut["index"]) and not k.get("planned") and \
                self.open_way(k["volume"], second, r):
            self.end_way("the door before it does not open by itself", second, r)
            self.begin_way(k["volume"], (self.box or {}).get("volume count"), second, r)
            return self.current_way is not None
        if not self.door_wait(u, goal, second, r):
            self.push_along(view, pad, now, second, r)
        return True

    @staticmethod
    def how(k, at):
        """How the leg to a place of the way K is made."""
        return k["hows"][at] if k.get("hows") else "walk"

    @staticmethod
    def tries_here(k):
        """The pushes at the way's next place."""
        if k.get("tried at") != k["at"]:
            k["tried at"], k["tries"] = k["at"], 0
        return k["tries"]

    # ---- the places reached

    def in_the_air(self, k, u, second, r):
        """Return True while waiting to see whether the unit has landed near the end of a leap.
        Return False if the landing check does not apply or the unit is too far from the landing.
        Once the height settles or the retries run out, mark the leap complete and return False.
        The unit walks the rest of the leg."""
        at, places = k["at"], k["places"]
        if not 0 < at < len(places) or self.how(k, at) != "leap":
            return False
        goal = places[at]
        if flat(u, goal) >= LANDED * flat(places[at - 1], goal) or abs(u[2] - goal[2]) > WAY_OVER:
            k.pop("lit", None)
            return False
        since, height, times = k.setdefault("lit", (second, u[2], 0))
        if second - since < WAY_LEAP_WAIT:
            return True
        if abs(u[2] - height) >= WAY_LEAP_CHANGE and times < WAY_LEAP_WAITS:
            k["lit"] = (second, u[2], times + 1)
            return True
        k["hows"] = k["hows"][:at] + ["walk"] + k["hows"][at + 1:]
        k["landed"] = at
        k.pop("leapt", None)
        k["note"]["leaps landed"] = k["note"].get("leaps landed", 0) + 1
        self._row(second, "the leap is over, %.2f from place %d and %.2f above it: the rest is walked" % (
            flat(u, goal), at + 1, u[2] - goal[2]), r)
        return False

    def run_up_to(self, k, at):
        """Whether place AT is the run-up of a jump that the unit is still to be brought to."""
        return at + 1 < len(k["places"]) and self.how(k, at + 1) in WAY_HOPS and k.get("aims", 0) < RUN_UP_PUSHES

    def reached(self, k, u, at, ride):
        """Whether the unit at U is at place AT of the way, or past it on the next leg."""
        places = k["places"]
        place, away = places[at], flat(u, places[at])
        if self.run_up_to(k, at):
            over = flat(u, places[at + 1]) - flat(place, places[at + 1])
            return -RUN_UP_UNDER <= over <= RUN_UP_OVER and away <= WAY_ON and abs(u[2] - place[2]) <= WAY_HIGH
        return away <= WAY_AT and (ride or at_waypoint_height(u, place)) or \
            at + 1 < len(places) and self.how(k, at + 1) not in WAY_HOPS and self.past_on_leg(u, place, places[at + 1])

    @staticmethod
    def past_on_leg(u, a, b):
        """Whether the unit at U is on the leg from place A to place B, and past A."""
        dx, dy = b[0] - a[0], b[1] - a[1]
        n = dx * dx + dy * dy
        if n <= 0.0 or not WAY_ON_FRACTION < ((u[0] - a[0]) * dx + (u[1] - a[1]) * dy) / n <= 1.0:
            return False
        return off_leg(u, a, b) <= WAY_ON and min(a[2], b[2]) - WAY_HIGH <= u[2] <= max(a[2], b[2]) + WAY_HIGH

    def take_reached(self, k, u, ride, second, r):
        """Move the way's next place on past those the unit has reached, or back to the run-up of a jump that was not up.
        Return True if it was moved either way."""
        places, note, at = k["places"], k["note"], k["at"]
        moved_on = False
        if k.pop("leapt", None) == at and at and not self.reached(k, u, at, ride) and u[2] < places[at][2] - WAY_AT:
            leaps = k.setdefault("leaps", {})
            if leaps.get(at, 0) < WAY_LEAPS:
                leaps[at] = leaps.get(at, 0) + 1
                note["leaps again"] = note.get("leaps again", 0) + 1
                self._row(second, "the jump to place %d of the way was not up (%.2f under it): again from place %d" % (
                    at + 1, places[at][2] - u[2], at), r)
                k["at"], k["aims"], k["fails"], k["stuck"], moved_on = at - 1, 0, 0, 0, True
        chain = k.pop("chain", None)
        if chain is not None:
            # Continue past the furthest place reached in this push. Otherwise use the nearest at the unit's height,
            # or the first place in the push if none qualify.
            pushed = range(chain[0], chain[1] + 1)
            came = [j + 1 for j in pushed if self.reached(k, u, j, ride)]
            if came:
                on = max(came)
            else:
                _, nearest = nearest_place(places_at_height(u, places, pushed))
                on = chain[0] if nearest is None else nearest
            if on > k["at"]:
                note["reached"] += on - k["at"]
                k["at"], k["fails"], moved_on = on, 0, True
        while k["at"] < len(places) and self.reached(k, u, k["at"], ride):
            k["at"], k["fails"], k["aims"], moved_on = k["at"] + 1, 0, 0, True
            note["reached"] += 1
        return moved_on

    # ---- off the way

    def pushed_off(self, k, u, second, r):
        """Try to rejoin the way when the unit is far from both ends of its leg.
        Return True if the unit cannot rejoin and the way ends. Return False if it rejoins or stays on its leg."""
        places, at = k["places"], k["at"]
        if self.planner is None or not at or self.retreat is not None or flat(places[at - 1], places[at]) > LEVEL_TRACK_GAP or \
                min(flat(u, places[at]), flat(u, places[at - 1])) <= WAY_FLUNG:
            return False
        # After a shove, discard out-of-range and unreadable distances before picking the nearest.
        if rejoin_way(k, nearby_places(u, places)):
            return False
        self.keep_remainder(k)
        self.end_way("pushed off it, %.1f from place %d" % (flat(u, places[at]), at + 1), second, r)
        return True

    def off_height(self, k, u, moved_on, second, r):
        """Look for a nearby place at the unit's height when it misses the height of its leg.
        Prefer the nearest later waypoint by horizontal distance. After a fall, the unit can go back
        up to WAY_FALLS times. Go back if no later waypoint qualifies, or if the nearest later one is
        beyond WAY_AHEAD and an earlier one is closer horizontally. Rank earlier waypoints by horizontal
        distance plus twice the height difference, breaking ties in favor of the later index."""
        places, at, note = k["places"], k["at"], k["note"]
        goal, before = places[at], places[at - 1] if at else places[at]
        fallen = not min(before[2], goal[2]) - WAY_HIGH <= u[2] <= max(before[2], goal[2]) + WAY_OVER
        beside = not at_waypoint_height(u, goal) and (
            flat(u, goal) <= WAY_AT or not moved_on and k["fails"] >= WAY_FAILS)
        if not fallen and not beside:
            return
        near = nearby_places(u, places)
        ahead, back = [n for n in near if n[1] > at], [n for n in near if n[1] < at]
        again = fallen and k.get("falls", 0) < WAY_FALLS
        if ahead and not (back and again and min(ahead)[0] > max(WAY_AHEAD, min(back)[0])):
            away, j = min(ahead)
            self._row(second, "the unit is %.2f off the height of place %d of the way: on at place %d, %.2f away" % (
                u[2] - goal[2], at + 1, j + 1, away), r)
            note["rejoined"] = note.get("rejoined", 0) + 1
        elif back and again:
            def rank(pair):
                away, index = pair
                return away + 2.0 * abs(u[2] - places[index][2]), -index

            away, j = min(back, key=rank)
            k["falls"] = k.get("falls", 0) + 1
            note["falls"] = note.get("falls", 0) + 1
            self._row(second, "the unit is %.2f off the height of place %d of the way: again from place %d, %.2f away" % (
                u[2] - goal[2], at + 1, j + 1, away), r)
        else:
            return
        k["at"], k["fails"] = j, 0

    def dropped_off(self, k, u, ride, second, r):
        """End the way and return True after STUCK_UNDER checks find the unit too far below its leg
        with no nearby place at its height. Count only when stuck checks are enabled.
        Riding a moving floor clears the count. Return False while the way continues."""
        places, at = k["places"], k["at"]
        low = lower_end_height(places, at)
        if ride or u[2] >= low - STUCK_DROP or any(
                away <= WAY_REACH for away, _ in places_at_height(u, places)):
            k["under"] = 0
        elif self.stuck_on:
            k["under"] = k.get("under", 0) + 1
        if k.get("under", 0) < STUCK_UNDER:
            return False
        self.keep_remainder(k)
        self.end_way("the unit dropped off it, %.1f under place %d" % (low - u[2], at + 1), second, r)
        return True

    def gained_nothing(self, k, u, second, r):
        """Skip a nearly reached place, backtrack or leave the way after repeated failures.
        Return None to continue this way, True if another way starts, or False if walking this way ends."""
        places, at, note = k["places"], k["at"], k["note"]
        goal = places[at]
        k["fails"] = 0
        near = flat(u, goal) <= 2.0 * WAY_AT and at_waypoint_height(u, goal)
        if (near or k.get("landed") == at) and at + 1 < len(places):
            k["at"] += 1
            note["reached"] += 1
            return None
        k["backs"] += 1
        note["backs"] += 1
        planned = is_planned_leg(k, at)
        if k["backs"] > (0 if planned else WAY_BACKS) or at == 0 or k.get("landed") == at:
            return self.leave_way(k, u, second, r)
        k["at"] -= 1
        there = self.stands_there(u, goal)
        if there:
            note.setdefault("stood there", []).append([at + 1, there])
        self._row(second, "no nearer place %d of the way in %d pushes%s: back to place %d" % (
            at + 1, WAY_FAILS, " (%s there)" % there if there else "", at), r)
        return None

    def leave_way(self, k, u, second, r):
        """Leave the current way. Return True when a shut door makes the unit take another way from the file.
        Otherwise the unit may rejoin the remaining route after a detour."""
        at, note = k["at"], k["note"]
        goal = k["places"][at]
        shut = self.door_ahead(u, goal)
        if shut is not None:
            self.shut_out[k["volume"]] = shut["index"]
            if self.other_way(k["volume"], shut, second, r):
                return True
        self.note_things(self.things_on(u, goal)[:THINGS_TOLD], note, second, r)
        self.keep_remainder(k)
        step = min(1.0, HELD_AHEAD / max(flat(u, goal), 0.01))
        self.plan_held += [[round(x, 2) for x in q] for q in ([a + step * (b - a) for a, b in zip(u, goal)], goal)]
        self.end_way("%d pushes in a row gained nothing on place %d (%.2f away, %.2f in height)%s" % (
            WAY_FAILS, at + 1, flat(u, goal), u[2] - goal[2],
            "" if at == 0 else ", after %d steps back" % (k["backs"] - 1)), second, r)
        return False

    def note_things(self, things, note, second, r):
        """Record objects on the blocked leg for the planner to avoid. Keep up to THINGS_KEPT objects.
        Drop the oldest entry first. Seeing an object again updates its position and size without changing its order."""
        if not things:
            return
        note["held by"] = [[kind, index, self.frame_place(at), round(size, 2)] for kind, index, at, size in things]
        self._row(second, "on that leg stand%s %s" % ("s" if len(things) == 1 else "", "; ".join(
            "object %d of type %d, %.2f about, at %.1f %.1f %.1f" % (
                (index, kind, size) + tuple(self.frame_place(at) if self.frame is not None else at))
            for kind, index, at, size in things)), r)
        for _, index, at, size in things:
            self.things[index] = (at[0], at[1], size + THING_ROUND)
        while len(self.things) > THINGS_KEPT:
            self.things.pop(next(iter(self.things)))

    # ---- the rests of a run

    def rest_here(self, k, second, r):
        """Start a rest if the unit has just passed a marked place on a run. Return True when the rest begins."""
        done = [j for j in k.get("rests") or () if j < k["at"]]
        if not done or not self.running():
            return False
        k["rests"] = k["rests"] - set(done)
        if k["at"] - max(done) != 1:
            return False
        k["run begun"], k["resting"] = False, max(done) + 1
        k.pop("run rest", None)
        self._row(second, "a rest at place %d of the way: standing until the shield is full (now %s)" % (
            max(done) + 1, "-" if self.vital is None else "%.2f" % self.vital["shield"]), r)
        return True

    def wait_to_run(self, view, pad, now, second, r):
        """Return True when starting a retreat or waiting for the shield before a run.
        Allow one retreat with a low shield, except at a marked rest. A hit, a nearby enemy or the time limit
        ends the wait for a full shield."""
        k, v = self.current_way, self.vital
        note = k["note"]
        if not self.running() or k.get("run begun"):
            return False
        shielded = v is not None and v["max shield"] > 0.0
        if shielded and v["shield"] < LEVEL_SHIELD_LOW and "gives way" not in k and "resting" not in k:
            k["gives way"] = True
            back = self.retreat_step(view, pad, now, second, r)
            k["gives way"] = False
            if back:
                note["gave way"] = [round(second, 1), round(v["shield"], 2)]
                return True
        since = k.setdefault("run rest", second)
        whole = v["shield"] + v["body"] if v is not None else 0.0
        k["rest best"] = max(k.get("rest best", 0.0), whole)
        struck = v is not None and whole < k["rest best"] - REST_FALL
        if shielded and v["shield"] < LEVEL_SHIELD_FULL and not struck and second - since < RUN_REST and \
                not any(o["distance"] <= LEVEL_FIGHT_RANGE for o in self.enemies()):
            return True
        k["run begun"] = True
        k.pop("rest best", None)
        if struck:
            note["struck at rest"] = note.get("struck at rest", 0) + 1
        if k.pop("resting", None) is not None:
            note.setdefault("rested", []).append([round(since, 1), round(second, 1), k["at"]])
        note.setdefault("run from", [round(second, 1), k["at"] + 1])
        self._row(second, "the way is run from place %d (the shield %s%s)" % (
            k["at"] + 1, "-" if v is None else "%.2f" % v["shield"], ", struck where it stood" if struck else ""), r)
        return False

    # ---- the push

    def calm(self, second):
        """Whether conditions allow several walking legs in one push.
        Require the player's recorded heading, recent health and shield readings, enough health and shield combined,
        and no nearby enemy the unit can fight."""
        v = self.vital
        return self.by_look and v is not None and second - v["second"] <= CALM_OLD and \
            v["shield"] + v["body"] >= CALM_WHOLE and not any(o["distance"] <= CALM_FAR for o in self.enemies())

    def push_along(self, view, pad, now, second, r):
        """One push at the way's next place, with the jump its leg asks for, or over several places at once."""
        k, u = self.current_way, r["unit center"]
        places, at, note = k["places"], k["at"], k["note"]
        goal, left = places[at], flat(u, places[at])
        note["pushes"] += 1
        self.walks += 1
        k["tries"] = self.tries_here(k) + 1
        s = self.stride(k, u, left)
        if s.jump:
            note["jumps"] = note.get("jumps", 0) + 1
        want = angle_change(angles(r["direction"])[1], bearing(u, goal))
        # A run near a fast vehicle or a "dash" way can keep the stick over between pushes.
        # Release it at a rest or the end of the way.
        wary = self.wary(second) and bool(k["runs"][at])
        dashed, most = wary or k["runs"][at] == "dash", WARY_READS if wary else DASH_READS
        if wary and not s.jump:
            s = s._replace(reads=min(s.reads, most))
        if not s.jump and not k.get("stuck", 0) and not k["fails"] and self.rate_walks >= RATE_WALKS and \
                self.door_ahead(u, goal) is None:
            legs = self.legs_on(k, r, second, s.reads, most if dashed else None)
            last = at + len(legs)
            dash = dashed and last + 1 < len(places) and last not in (k.get("rests") or ()) and self.running()
            if legs or dash:
                self.push_over(view, pad, now, second, r, [(want, s.reads)] + legs, dash)
                return
        self._push(view, pad, now, second, r, "walk", stride_steps(want, s),
                   "the level: the way to %s, place %d of %d (%d reads%s, %.2f to it)" % (
                       way_name(k["volume"], k["note"].get("aim")), at + 1, len(places), s.reads, stride_words(s), left),
                   reads=s.reads, way_step=(k, at))

    def stride(self, k, u, left):
        """Return the Stride of the push at the way's next place, LEFT away.
        Call it once for each push: it also notes in K a jump about to be made, or counts a push at a run-up.
        Beyond WAY_FAR a push has a jump after WAY_STUCK blocked ones, and at every other one from there on, where
        blind_jump() allows it. A planner's "jump" leg also jumps on odd tries beyond WAY_FAR."""
        at, how, stuck, rate = k["at"], self.how(k, k["at"]), k.get("stuck", 0), self.pace()
        goal, far = k["places"][at], left > WAY_FAR
        reads, share, leap = reads_for(left, rate, LEVEL_SEARCH_READS, 2), 1.0, 0
        if k.get("planned") and self.by_edges():
            reads = min(reads, EDGE_READS)      # (such a way goes by edges as near as the unit is wide)
        if how in WAY_HOPS:
            k["leapt"] = at
        elif self.run_up_to(k, at) and not far:
            k["aims"] = k.get("aims", 0) + 1
            share = max(RUN_UP_SHARE, min(1.0, left / (reads * rate)))
        jump = how == "crouched"
        if far and not jump:
            retry_jump = stuck >= WAY_STUCK and (stuck - WAY_STUCK) % 2 == 0 and self.blind_jump(u, goal)
            jump = retry_jump or (how == "jump" and k["tries"] % 2 == 1)
        if jump:
            reads = max(reads, CROUCH_REACH if how == "crouched" else 2 * WAY_JUMP + 1)
        if how == "leap" and far:               # (the stick held over from the run to the landing)
            leap = max(1, int(round(k.get("leap run", {}).get(at, WAY_LEAP_RUN) / rate)))
            reads, jump = max(leap + 2 * WAY_JUMP + 1, int(round(left / rate))), True
        return Stride(reads, share, jump, how == "crouched", leap)

    def legs_on(self, k, r, second, reads, most):
        """Return extra legs for this push as (degrees left of the view, reads) pairs.
        Stop at a rest or before a crouched jump, a leap, a shut door or a height change greater than RUN_LEVEL.
        A run can combine legs even on a planned stretch. Ordinary walks can do so only off that stretch when calm.
        Add legs only while the total reads fit within MOST, or RUN_READS if MOST is None.
        This check does not shorten the first leg."""
        places, last, yaw = k["places"], k["at"], angles(r["direction"])[1]
        calm = self.calm(second) and not is_planned_leg(k, last)
        legs, total = [], reads
        while (self.running() or calm) and last + 1 < len(places) and last not in (k.get("rests") or ()):
            a, b = places[last], places[last + 1]
            if not (k["runs"][last + 1] or self.hasty() or calm) or self.how(k, last + 1) in WAY_HOPS or \
                    self.door_ahead(a, b) is not None or abs(b[2] - a[2]) > RUN_LEVEL:
                break
            n = max(1, int(round(flat(a, b) / self.pace())))
            if most is not None and most - total >= DASH_PARTIAL_MIN:
                n = min(n, most - total)        # (a part of the leg: the next push goes on from there)
            if total + n > (most or RUN_READS):
                break
            legs.append((angle_change(yaw, bearing(a, b)), n))
            total, last = total + n, last + 1
        return legs

    def push_over(self, view, pad, now, second, r, legs, dash):
        """One push over the LEGS [(degrees left of the view, reads)]; DASH: the stick stays over at its end."""
        k, u = self.current_way, r["unit center"]
        last = k["at"] + len(legs) - 1
        steps, before = [], None
        for want, n in legs:
            step = ("stick", ["left"] + toward(want))
            steps.append(step if before is None else step + ("+%dr" % before,))
            before = n
        # (a dash's push ends with a step that lets go only the look stick, which nothing holds)
        steps.append(("stick", ["right" if dash else "left", "0", "0"], "+%dr" % before))
        reads = sum(n for _, n in legs)
        k["chain"] = (k["at"], last)
        k["note"]["chained"] = k["note"].get("chained", 0) + len(legs) - 1
        if dash:
            k["note"]["dashed"] = k["note"].get("dashed", 0) + 1
        self._push(view, pad, now, second, r, "walk", steps,
                   "the level: the way to %s, places %d to %d of %d in one push (%d reads, %.2f to the last)" % (
                       way_name(k["volume"], k["note"].get("aim")), k["at"] + 1, last + 1, len(k["places"]), reads,
                       flat(u, k["places"][last])),
                   reads=reads, way_step=(k, last), go=dash, quick=dash, dash=dash)
