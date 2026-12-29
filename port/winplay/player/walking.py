"""port/winplay/player/walking.py: choose where to join a way, when to leave it and where to go next.

Start with begin_way() to see how the unit joins a way from the file and end_way() to see how it leaves.
An "onward" line links one volume to the next. The planner can also supply a way.
If the unit gets stuck or pushed off a way, detour_step() asks the planner for a way back.
way_walk.py steers the unit along the chosen way."""

import math

from winplay.geometry import angle_change, flat, frame_to_world
from winplay.player.common import DASH_HOLD, STUCK_DROP, VOLUME_COUNT_SPEC, WAY_HIGH, WAY_HOPS, WAY_JOIN
from winplay.player.plans import HELD_TOLD
from winplay.player.way_files import way_name
from winplay.player.way_walk import (
    WAY_REACH, WayWalk, first_file_index, lower_end_height, nearest_place, places_at_height, way_marks)

WAYS_KEPT = 60                  # the way notes the report keeps, including failed attempts to join
HURRY = 20.0                    # seconds without distant fights after a box whose onward way is walked at once
ONWARD_DELAY = 6.0             # seconds without a target before trying a nearby onward way on a level with goals
REST_NEAR = 1.0                 # a "rest" line's place is the way's own place this near it
# Minimum distances along the remaining way on successive tries, clearance from obstacles and detours per volume.
DETOUR_ON, DETOUR_CLEAR, DETOURS = (3.0, 8.0, 16.0, 30.0), 0.6, 8

# These numbers tell from the unit's own positions that the floor under it is moving (note_ride, riding).
# Three positions give two intervals. In both, the unit must move up or down in the same direction
# by at least RIDE_UP and at least twice the horizontal distance. RIDE_MAX_GAP is in seconds.
# Ignore height near the moving floor for up to RIDE_FOR seconds and within RIDE_NEAR horizontally.
RIDE_EVERY = 0.5                # minimum seconds between recorded positions
RIDE_UP, RIDE_MAX_GAP, RIDE_FOR, RIDE_NEAR = 0.2, 4.0, 45.0, 8.0

# begin_way() builds self.current_way from the way file. planned_way() in plans.py builds it from a planner's answer.
# way_walk.py updates it as the unit moves, along with the parts named below.
#   volume                      the volume it leads to, None for a way to an enemy, a weapon or a thing
#   places, hows, runs          world positions, how the unit reaches each one, and whether it runs that leg
#                               A file uses "walk", "crouched" or "leap" and omits hows when every leg is a walk.
#                               A planner can also specify "jump". A run marked "dash" keeps the stick held over.
#   leap run                    {a leap's index: the distance to run before jumping}
#   at                          the index of the place gone to now
#   note                        its note in the report
#   planned, file from          True for a planner's way; where the file's own places begin again in it (plans.py)
#   rests, presses              the indices of the places it rests at; {index: the switch pressed there} (switches.py)
#   fails, backs, stuck         the pushes in a row that gained nothing, the steps back a place, the pushes that hardly moved
#   tries, tried at             the pushes at one place, and that place's index
#   under, falls                the checks in a row that found the unit far below its leg; the times it joined the way
#                               again further back after a fall
#   doors                       {a shut door's index: the second it was first found ahead} (doors.py)
#   press note                  the note of the switch worked last (switches.py)
#   aims, leapt, leaps          the pushes at a run-up; the index of the jump just made; {index: the retries of it}
#   lit, landed                 (second, height, waits) of a unit that may be in the air yet beside a leap's landing; the index
#                               of a leap that is over before its place: the rest of that leg is walked
#   chain                       (first, last): the places that the last push went over
#   run begun, run rest, rest best    whether the run has begun, when the shield wait began, and the highest combined
#                                    health and shield reading during the wait
#   resting, gives way          the number of the rest it is at; True while trying to start the one retreat before a
# run,
#                               False after the try
#   press back                  the index of the switch it has gone back for (switches.py)
#   stay at, staying, stayed    the place of a "stay" line, since when it stays there, and whether a door was still shut as it
#                               went on; door wait: it waits beside a shut door (doors.py)
#   through                     the source volume of an immediate onward way or chain (level.py, walking.py)


class Walking(WayWalk):
    """Start and end walks for LevelAnswer (level.py).
    self.current_way is the route the unit follows, or None. self.trip records the latest wait for the report
    (choosing.py). WAY_HOPS lists the jump types the unit retries from the preceding place."""

    def fresh(self):
        self.current_way = None
        self.kept_notes = []                    # the walks kept for the report
        self.plan_held = []                     # the places that held it
        self.detours = []                       # what came of each detour
        self.dash_at = None                     # when a push that keeps the stick over was judged
        Walking.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.chained = None                     # the last destination recorded by follow_through(), until the next wait
        self.without_target_since = None
        self.onward_destinations_tried = set()
        self.ride, self.rode = None, []         # a moving floor: when and where; the last reads
        self.things = {}                        # what stood on a leg that held the unit: (x, y, radius) by object
        self.detour = None                      # the way to come back to

    def running(self):
        """Whether the unit is on a way it runs, and not off it for its shield."""
        k = self.current_way
        return k is not None and self.retreat is None and k["at"] < len(k["runs"]) and bool(k["runs"][k["at"]] or self.hasty())

    def hasty(self):
        """Whether the unit on its way to a volume has no round left: it goes on past the enemies then."""
        return self.current_way is not None and self.current_way["volume"] is not None and self.unarmed()

    def dashing(self, second):
        """Whether the move stick is held over between two pushes of a dash."""
        return self.left_on and self.dash_at is not None and second - self.dash_at <= DASH_HOLD and self.running()

    def frame_turn(self, vector):
        """The way VECTOR points, in degrees to the left of the start frame's forward (of the world's, with no frame)."""
        turned = math.degrees(math.atan2(vector[1], vector[0]))
        _, facing = self.frame or (None, 0.0)
        return round(turned if self.frame is None else angle_change(math.degrees(facing), turned), 0)

    # ---- a floor that moves

    def note_ride(self, u, second):
        """Record the unit's position U and check the last three readings for a moving floor.
        If both intervals show enough vertical travel in the same direction, save the time and position for riding()."""
        if self.rode and second - self.rode[-1][0] < RIDE_EVERY:
            return
        self.rode = [(at, place) for at, place in self.rode if second - at <= 2.0 * RIDE_MAX_GAP][-2:] + [(second, list(u))]
        if len(self.rode) < 3:
            return
        pairs = list(zip(self.rode, self.rode[1:]))
        ups = [b[2] - a[2] for (_, a), (_, b) in pairs]
        if ups[0] * ups[1] > 0.0 and all(
                abs(up) >= max(RIDE_UP, 2.0 * flat(a, b)) and after - before <= RIDE_MAX_GAP
                for up, ((before, a), (after, b)) in zip(ups, pairs)):
            if self.ride is None:
                (began, _), _, (ended, _) = self.rode
                self._row(second, "the floor under the unit moves (%.2f in %.1f s): the heights of the way's places are left "
                                  "out of account here" % (sum(ups), ended - began), None)
            self.ride = (second, list(u))

    def riding(self, u, second):
        """Whether the unit at U is on, or just off, a floor that moves."""
        since, place = self.ride or (None, None)
        if self.ride is not None and (second - since > RIDE_FOR or flat(u, place) > RIDE_NEAR):
            self.ride = None
        return self.ride is not None

    # ---- the ways on, from one box to the next

    def way_on_from(self, vol):
        """The way file's "onward" line of volume VOL: (the volume it leads to or None, the seconds of the stand before it is
        walked; 0: at once, from inside the box)."""
        return self.rules("onwards").get(vol, (None, 0.0))

    def walk_onward(self, second, r):
        """The way on is begun during the stand after a passed wait, once for each stand."""
        stand = self.open_stand()
        script, at = self.passed[-1] if self.passed else (None, None)
        if stand is None or not self.passed or self.current_way is not None or stand.get("onward") or \
                script != stand["script"] or self.chained is not None:
            return
        vol, seconds = self.way_on_from(at)
        if vol is None or second - stand["from"] < seconds:
            return
        stand["onward"] = vol
        self.end_hunt("the way on is walked", second)
        self._row(second, "the stand after volume %d has lasted %.0f s: the way file's way to volume %d is walked meanwhile" % (
            at, second - stand["from"], vol), r)
        self.begin_way(vol, self.watch_value(VOLUME_COUNT_SPEC), second, r, on=True)

    def hurrying(self, second):
        """Whether the unit avoids distant fights near an immediate onward way.
        This applies only while the unit has no way to follow. Passing the wait restarts the HURRY timer.
        For a structure change the timer can start when the approach ends and restart on entry into the box."""
        if not self.rules("onwards") or self.trip is None or self.current_way is not None:
            return False
        if self.target is not None and self.change is None:
            since = self.trip.get("through at")
        elif self.target is not None:
            # (a structure change by such a volume: from the end of the way to it on)
            way = self.kept_notes[-1] if self.kept_notes else None
            since = self.trip.get("inside at")
            if since is None and way is not None and way["volume"] == self.index:
                since = way["to"]
            since = since if self.leads_on(self.index) else None
        else:
            since = self.trip.get("passed at") if self.passed and self.leads_on(self.last_passed()) else None
        return since is not None and second - since < HURRY

    def leads_on(self, vol):
        """Whether a way on from volume VOL is walked at once."""
        to, seconds = self.way_on_from(vol)
        return to is not None and seconds <= 0.0

    def go_through(self, vol, count, through, second, r):
        """Try to join the onward way from volume THROUGH to volume VOL.
        Return True if the unit joins it. Keep THROUGH as the source volume even if the wait passes
        before the unit is seen inside its box."""
        self.begin_way(vol, count, second, r, on=True)
        if self.current_way is not None:
            self.current_way["through"] = through
        return self.current_way is not None

    def walk_through(self, second, r):
        """Try an immediate onward way inside the current box, before the script confirms the wait has passed.
        Return True if the unit joins the way. Even a failed try counts for this wait."""
        if not self.leads_on(self.index) or self.change is not None or self.target in self.outs or \
                self.trip.get("through") is not None:
            return False
        vol, _ = self.way_on_from(self.index)
        self.trip["through"], self.trip["through at"] = vol, round(second, 1)
        self._row(second, "in volume %d's box: the way file's way on to volume %d is walked at once" % (self.index, vol), r)
        return self.go_through(vol, (self.box or {}).get("volume count"), self.index, second, r)

    def way_on_again(self, tests, second, r):
        """Try the nearest immediate onward way when no wait gives the unit a target.
        A save or checkpoint can leave the unit past one wait but short of the next. Try each destination once
        per reset and skip goals already passed. Return True if the unit joins a way."""
        if self.without_target_since is None:
            self.without_target_since = second   # Time spent fighting counts too.
        if not self.goals() or self.current_way is not None or self.retreat is not None or \
                second - self.without_target_since < ONWARD_DELAY:
            return False
        near, u = [], r.get("unit center")
        done = max([self.goal_rank(v) or 0 for _, v in self.passed] or [-1])
        for vol, (to, seconds) in self.rules("onwards").items():
            rank = self.goal_rank(to)
            if rank is not None and rank <= done or seconds > 0.0 or to in self.onward_destinations_tried or \
                    vol in [v for _, v in tests or []]:
                continue
            count = self.watch_value(VOLUME_COUNT_SPEC)
            far = self.way_near(to, count, u)
            if far is None:         # (try any place on the way before it)
                far = self.way_near(vol, count, u)
            if far is not None:
                near.append((far, to, vol, count))
        if not near:
            return False
        far, to, vol, count = min(near)
        self.onward_destinations_tried.add(to)
        self._row(second, "nothing to go for, and the way on from volume %d to volume %d is %.2f away: walked" % (
            vol, to, far), r)
        return self.go_through(to, count, vol, second, r)

    def follow_through(self, view, pad, now, second, r):
        """Follow a way begun inside a volume and try the next immediate onward way when this one finishes.
        Return True if retreating, following the way or joining the next one takes this turn.
        Return False when the chain ends or the unit cannot continue it."""
        k = self.current_way
        if self.retreat_step(view, pad, now, second, r) or self.follow_way(view, pad, now, second, r):
            return True
        self.chained = k["volume"]
        if not self.leads_on(k["volume"]) or k["at"] < len(k["places"]):
            return False
        vol, _ = self.way_on_from(k["volume"])
        self._row(second, "at the end of the way to volume %d: on to volume %d at once" % (k["volume"], vol), r)
        if not self.go_through(vol, None, k["through"], second, r):
            return False
        if self.trip is not None:
            self.trip["through at"] = round(second, 1)
        return True

    # ---- a way begun and ended

    @staticmethod
    def way_note(volume, places, second, **more):
        return dict({"volume": volume, "run second": round(second, 1), "places": places, "joined": None, "reached": 0,
                     "pushes": 0, "failed": 0, "backs": 0, "ended": None, "to": None}, **more)

    def keep_note(self, note):
        if len(self.kept_notes) < WAYS_KEPT:
            self.kept_notes.append(note)
        return note

    def join_at(self, vol, places, first_moving, second, r, on):
        """Return the nearest distance and index at the unit's height, or (infinity, None).
        For an onward way with no such place within WAY_REACH, assume a moving floor.
        Try nearby places from index FIRST_MOVING onward regardless of height."""
        u = r["unit center"]
        away, at = nearest_place(places_at_height(u, places))
        if on and away > WAY_REACH:
            candidates = ((flat(u, q), j) for j, q in enumerate(places) if j >= first_moving)
            away, at = nearest_place(pair for pair in candidates if pair[0] <= WAY_JOIN)
            if at is not None:
                self.ride = (second, list(u))
                self._row(second, "no place of the way to volume %d at the unit's height: a floor that moves, joined by its "
                                  "flat distance" % vol, r)
        return away, at

    def swap_way(self, vol, index):
        """Take alternative INDEX for VOL and put the old way last among the alternatives."""
        others = self.ways["ors"][vol]
        others.append(self.ways["ways"][vol])
        self.ways["ways"][vol] = others.pop(index)

    def begin_way(self, vol, count, second, r, on=False):
        """Join the file's way to VOL, including any ways leading to it, at the nearest place or the next one.
        Clear self.current_way even if there is no way to join. ON lets join_at() assume a moving floor."""
        self.current_way = None
        ways = self.ways_here(count)
        if not ways or not ways["ways"].get(vol) or self.frame is None:
            return
        self.open_way(vol, second, r)
        places, linked = self.linked_way(vol, ways)
        places = [frame_to_world(self.frame, q) for q in places]
        # LINKED lists the destination first. Where join_at takes the floor to move, it tries only the places of the
        # destination's own way and of the one just before it.
        first_moving = len(places) - sum(len(ways["ways"][v]) for v in linked[:2])
        away, at = self.join_at(vol, places, first_moving, second, r, on)
        note = self.keep_note(self.way_note(vol, len(places), second))
        if len(linked) > 1:
            note["with the ways to"] = linked[:0:-1]
        if away > WAY_REACH:
            note["ended"] = "no place of it within %g of the unit (the nearest %s)" % (
                WAY_REACH, "%.2f away" % away if at is not None else "on another height")
            self._row(second, "the way file's way to volume %d (%d places): %s; answered as without a way" % (
                vol, len(places), note["ended"]), r)
            return
        u = r["unit center"]
        if at + 1 < len(places) and flat(u, places[at + 1]) < flat(places[at], places[at + 1]) and \
                abs(u[2] - places[at + 1][2]) <= WAY_HIGH:
            at += 1                 # (the unit is on its way to the next one already)
        note["joined"] = at + 1
        self.current_way = {"volume": vol, "at": at, "fails": 0, "backs": 0, "note": note,
                            **self.file_way(ways, linked, places, at)}
        self._row(second, "the way file's way to volume %d%s: %d places, joined at place %d, %.2f away" % (
            vol, "" if len(linked) == 1 else " (after its ways to volume%s %s)" % (
                "s" if len(linked) > 2 else "", ", ".join("%d" % v for v in linked[:0:-1])),
            len(places), at + 1, flat(u, places[at])), r)

    def file_way(self, ways, linked, places, at):
        """Keep the file's instructions with its world positions, even while waiting for a plan."""
        legs = self.way_legs(ways, linked)
        return {"places": places, **legs, **self.way_stops(ways, linked, places, at, legs["runs"])}

    @staticmethod
    def way_legs(ways, linked):
        """How the legs of a way of the file are made: which are run, and which are jumps, with each leap's run before it."""
        runs, hows, leap_runs = [], [], {}
        for v in reversed(linked):
            jumps, leaps = ways["jumps"].get(v, ()), dict((tuple(q), run) for q, run in ways["leaps"].get(v, ()))
            for q in ways["ways"][v]:
                if tuple(q) in leaps:
                    leap_runs[len(hows)] = leaps[tuple(q)]
                hows.append("crouched" if q in jumps else "leap" if tuple(q) in leaps else "walk")
                runs.append("dash" if v in ways["dashes"] else v in ways["runs"])
        if any(how in WAY_HOPS for how in hows):
            return {"runs": runs, "hows": hows, "leap run": leap_runs}
        return {"runs": runs}

    def way_stops(self, ways, linked, places, at, runs):
        """Match rests and switches to the nearest places on the way.
        Keep a rest if its nearest place is within REST_NEAR, on a run and at or after AT.
        Keep unpressed switches on the destination's own way even if joined past them."""
        def nearest(q):
            return min(range(len(places)), key=lambda j: math.dist(places[j], q))
        rests, presses = set(), {}
        for v in linked:
            for q in (frame_to_world(self.frame, q) for q in ways["rests"].get(v, ())):
                j = nearest(q)
                if j >= at and runs[j] and math.dist(places[j], q) <= REST_NEAR:
                    rests.add(j)
            for q in (tuple(frame_to_world(self.frame, q)) for q in ways["presses"].get(v, ())):
                j = nearest(q)
                if q not in self.pressed and (v == linked[0] or j >= at):
                    presses[j] = q
        stops = {}
        if rests:
            stops["rests"] = rests
        if presses:
            stops["presses"] = presses
        return stops

    def end_way(self, why, second, r=None):
        """End the current way and reset progress so the straight walk and the search can resume."""
        k = self.current_way
        if k is None:
            return
        u, at, places = (r or {}).get("unit center"), k["at"], k["places"]
        if u and at < len(places) and k["volume"] is not None:
            low = lower_end_height(places, at)
            self.dropped = {"second": second, "height": low, "volume": k["volume"], "passed": len(self.passed)} \
                if u[2] < low - STUCK_DROP else None
        self._row(second, "the way to %s ends at place %d of %d: %s%s" % (
            way_name(k["volume"], k["note"].get("aim")), min(at + 1, len(places)), len(places), why,
            "; the unit at %.1f %.1f %.1f" % tuple(self.frame_place(u)) if u and self.frame is not None else ""), r)
        self.close_way(why, second)
        self.goal_best, self.goal_best_at, self.blocked, self.no_gain = None, second, 0, 0

    # ---- the detours

    def keep_remainder(self, k):
        """Save the remaining places from the way file so a detour can rejoin them."""
        start = max(k["at"], first_file_index(k))
        tried = sum(1 for d in self.detours if d["volume"] == k["volume"])
        if self.planner is None or start >= len(k["places"]) or k["volume"] is None or tried >= DETOURS:
            self.detour = None
            return
        hows = k.get("hows") or ["walk"] * len(k["places"])
        self.detour = {"volume": k["volume"], "places": k["places"][start:], "hows": hows[start:], "runs": k["runs"][start:],
                       "tries": 0, **way_marks(k, start, 0)}

    def detour_place(self, d):
        """Return the next place to rejoin the saved portion of the route in D.
        Skip crouched jumps, leaps and places too close to obstacles. Return None when no candidate remains."""
        while d["tries"] < len(DETOUR_ON):
            along, want = 0.0, DETOUR_ON[d["tries"]]
            d["tries"] += 1
            for j in range(1, len(d["places"])):
                q = d["places"][j]
                along += flat(d["places"][j - 1], q)
                if along >= want and j > d.get("to", 0) and d["hows"][j] not in WAY_HOPS and all(
                        flat(q, (x, y)) > size + DETOUR_CLEAR for x, y, size in self.things.values()):
                    d["to"] = j
                    return q
        return None

    def detour_step(self, second, r):
        """Whether a detour back to a held way of the file is asked for or waited for, or has just become the way walked."""
        d, (_, going_for) = self.detour, self.target or (None, None)
        if d is None or self.target is None or d["volume"] != going_for:
            self.detour = None
            return False
        asked = d.get("asked")
        if asked is not None:
            a = self.plan_reply(asked["id"], asked["at"], second)
            if a is None:
                return True
            d["asked"] = None
            if a.get("way"):
                if self.stale("detour", asked["from"], r):
                    d["tries"] = max(0, d["tries"] - 1)
                elif a.get("whole"):
                    self.take_detour(d, a, second, r)
                    return True
        q = self.detour_place(d)
        if q is None:
            self._row(second, "no detour back to the file's way to %s (%d places tried)" % (
                way_name(d["volume"]), d["tries"]), r)
            self.detour = None
            return False
        u = list(r["unit center"])
        number = self.planner.ask({"from": u, "to": list(q), "blocked": self.plan_held[-HELD_TOLD:],
                                   "avoid": self.avoided() + [list(t) for t in self.things.values()]})
        if number is None:
            self.detour = None
            return False
        d["asked"] = {"id": number, "at": second, "from": u}
        return True

    def append_file_way(self, route, start):
        """Continue the planned way with the file legs from START, just past the join."""
        k = self.current_way
        planned = len(k["places"])
        k["file from"] = planned
        k["places"].extend(route["places"][start:])
        k["runs"].extend(route["runs"][start:])
        hows = route.get("hows") or ["walk"] * len(route["places"])
        k["hows"].extend(hows[start:])
        k.update(way_marks(route, start, planned))
        k["note"]["places"] = len(k["places"])

    def take_detour(self, d, answer, second, r):
        """Follow the planner's ANSWER and then the remainder of the file's way."""
        way, to = answer["way"], d["to"]
        # Run the detour if it rejoins a run.
        self.current_way = self.planned_way(way, second, d["volume"], run=d["runs"][to],
                                            **{"back on the file's way after": len(way)})
        self.append_file_way(d, to + 1)
        self.detours.append({"volume": d["volume"], "run second": round(second, 1), "places": len(way),
                             "length": answer.get("length"), "try": d["tries"],
                             "back at": self.frame_place(d["places"][to]) if self.frame else None})
        self._row(second, "a detour of %d places, %.1f long, back to the file's way to %s: %d of its places left" % (
            len(way), answer.get("length") or 0.0, way_name(d["volume"]), len(d["places"]) - to - 1), r)
        self.detour = None
