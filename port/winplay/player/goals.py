"""Match a way file to the current level, decide which goals the player can pursue and answer
requests for routes from outside the run.

Start with ways_here to see how the player selects a file. goal_waits filters the script waits
and goal_change chooses a change of structure. service_plan_file handles requests in the run's folder.
note_frame finds the player's start frame. held and too_early apply the file's "hold" and "after" lines.
The last part tells how near the unit is to the file's ways.

The file gives positions relative to the player's starting position and facing. This lets the same ways
work wherever the level lies in the world. See way_files.py for the file format."""

import math
import os

from winplay.geometry import angle_change, angles, box_centre, box_parts, flat, frame_to_world, volume_centre, world_to_frame
from winplay.player.common import LEVEL_GO_ON, WAY_HIGH, WAY_JOIN
from winplay.player.scripts_read import expr_calls, structure_goal
from winplay.player.way_files import complete, read_ways

WAY_LINK = 2.0                  # a way whose last place is this near another's first leads on into it
SETTLED = 0.5                   # degrees and distance within which two reads in a row are a settled start
PLAN_ASK, PLAN_TOLD = "plan-now", "plan-now.txt"        # in the run's folder: ways asked for from outside, and the answers
PLAN_ASKS = 40                  # the lines taken of one such file
PLAN_OVER_FLOOR = 0.6           # a way asked for from a box begins so far over its floor
NOTES_KEPT = 40                 # the holds, and the waits that were too early, the report keeps


def last_passed_rank(goals, passed):
    """Return the highest rank containing a passed volume, or -1 if none match."""
    return max((k for k, group in enumerate(goals) if any(v in group for v in passed)), default=-1)


class Goals:
    """What the way file says of the level."""

    def fresh(self):
        self.ways_all = []                          # the way files given, one for each level
        self.ways, self.ways_off = None, None       # the one used now; why it is not used in this level
        self.rereads = []                           # when it was read again, and the volumes whose ways had changed
        self.frame, self.frame_from = None, None    # the player's start: (centre, facing in radians); where that is from
        self.frame_read, self.frame_last = None, None   # the run's own settled read of it; the latest read taken
        self.frame_first, self.frame_over = None, False     # since when one is waited for; whether it is given up
        self.hold, self.holds, self.held_done = None, [], set()     # the hold that is on; each one's note; those over
        self.early, self.earlies = {}, []           # the waits not gone for yet; each one's note
        self.goals_told = False                     # whether the places of the goals were told
        self.plan_ask, self.plan_asked = None, []   # the file that asks for ways; those asked for

    def take_ways(self, ways):
        """The way files as the run was given them: a list, one, or none."""
        self.ways_all = [complete(w) for w in (ways if isinstance(ways, (list, tuple)) else [ways] if ways else [])]
        if self.ways_all:
            self.use_ways(self.ways_all[0])

    def use_ways(self, ways):
        self.ways, start = ways, ways.get("start")
        self.frame, self.frame_from = None, None
        if start:
            *place, facing = start
            self.frame, self.frame_from = (place, math.radians(facing)), "the way file's start line"

    def rules(self, name):
        """The way file's lines of one kind (way_files.complete()); none in a level it is not for."""
        return self.ways[name] if self.ways and not self.ways_off else {}

    def turn_ways(self, count):
        """Switch to the way file for a level of COUNT trigger volumes. Return False if no other file is for it."""
        ways = next((w for w in self.ways_all if w.get("level") == count and w is not self.ways), None)
        if ways is None:
            return False
        self.use_ways(ways)
        self.ways_off, self.goals_told = None, False
        self.frame_read, self.frame_last, self.frame_first, self.frame_over = None, None, None, self.resumed
        self._row(self.last_second, "a level of %d trigger volumes: the way file %s is used from here on" % (
            count, ways.get("file")), None)
        return True

    def ways_here(self, count):
        """Return the way file's lines for this level, which has COUNT trigger volumes, or None if no file is for it.
        When the file in use is for another level, switch to the right one, or turn the ways off if there is none.
        A file with no "level" line is used in every level, and so is any file while COUNT is None."""
        if not self.ways or self.ways_off:
            return None
        level = self.ways.get("level")
        if level is None or count is None or count == level or self.turn_ways(count):
            return self.ways
        self.ways_off = "the way file is for a level of %d trigger volumes, this one has %d" % (level, count)
        self._row(self.last_second, "%s: its ways are not used" % self.ways_off, None)
        return None

    def reread_ways(self, second):
        """The way file read again when it has changed, so a way learnt from one run can be given to another that is still on
        its way there. An unreadable file leaves the ways as they are. A removed goal can end the current search and wait."""
        path = self.ways.get("path") if self.ways else None
        if path is None:
            return
        try:
            changed = os.stat(path).st_mtime_ns
            if changed == self.ways["changed"]:
                return
            self.ways["changed"] = changed
            new = read_ways(path)
        except (OSError, ValueError) as e:
            self._row(second, "the way file changed and is not used (%s): the ways as read before" % e, None)
            return
        told = sorted(v for v in set(new["ways"]) | set(self.ways["ways"])
                      if new["ways"].get(v) != self.ways["ways"].get(v))
        self.ways_all = [new if w is self.ways else w for w in self.ways_all]
        self.ways = new
        self.rereads.append([round(second, 1), told])
        self._row(second, "the way file changed and is read again: ways to volume%s %s new or changed" % (
            "" if len(told) == 1 else "s", ", ".join(str(v) for v in told) or "-"), None)
        if self.target is None:
            return
        if self.index in told:
            self.plan_tries.pop(self.target, None)
            self.search_joins.pop(self.target, None)
        if self.current_way is None and self.goals() and self.goal_rank(self.index) is None:
            self._row(second, "volume %d is no goal of the way file any more: another wait is gone for" % self.index, None)
            self.end_search("the volume is no goal any more", second)
            self.drop_wait()

    # ---- the player's start frame

    def frame_place(self, point):
        """A point in the start frame, or in the world where there is no frame, rounded either way."""
        if point is None:
            return None
        return [round(x, 2) for x in (world_to_frame(self.frame, point) if self.frame is not None else point)]

    def note_frame(self, second, r):
        """Records the player's start frame, or reports the difference from the one in the way file.
        Returns True once successive reads have increasing timestamps and agree on horizontal position and facing.
        The first view may still face the default direction."""
        if self.frame_read is not None:
            return True
        centre, turned = list(r["unit centre"]), angles(r["direction"])[1]
        last, self.frame_last = self.frame_last, (centre, turned, r["second"])
        last_centre, last_turned, last_second = last or (None, None, None)
        if last is None or r["second"] <= last_second or flat(last_centre, centre) > SETTLED or \
                abs(angle_change(last_turned, turned)) > SETTLED:
            return False
        self.frame_read = (centre, turned)
        if self.frame is None:
            self.frame, self.frame_from = (centre, math.radians(turned)), "the run's first settled read"
            self._row(second, "the player's start frame, for the way file's places: the unit's centre and a view turned %.1f "
                              "degrees, as first read settled" % turned, None)
        else:
            there, (_, facing) = world_to_frame(self.frame, centre), self.frame
            self._row(second, "the player's start frame is the way file's; the run's first settled read of the player is at "
                              "%.2f %.2f %.2f in it, its view %.1f degrees from the frame's" % (
                                  *there, angle_change(math.degrees(facing), turned)), None)
        return True

    # ---- ways asked for from outside

    def plan_place(self, text):
        """What one end of a line of PLAN_ASK names: a trigger volume's number, or X,Y,Z in the way file's frame."""
        nums = [float(x) for x in text.split(",")]
        if len(nums) == 3:
            return {"to": frame_to_world(self.frame, nums)}
        if len(nums) != 1:
            raise ValueError(text)
        parts = box_parts(self.read_box(int(nums[0])))
        if parts is None:
            raise ValueError("volume %s cannot be read" % text)
        return {"box": parts._asdict()}

    def plan_start(self, text):
        """Where a way asked for begins: "here", a place, or the middle of a volume's box, over its floor."""
        if text == "here":
            return list(self.unit_at)
        at = self.plan_place(text)
        if "to" in at:
            return at["to"]
        middle = volume_centre(*box_parts(at["box"], ""))
        return [middle[0], middle[1], at["box"]["position"][2] + PLAN_OVER_FLOOR]

    def service_plan_file(self):
        """Submit up to PLAN_ASKS nonblank lines of "FROM TO" requests from PLAN_ASK and collect ready answers.
        Append answers and rejected requests to PLAN_TOLD. Both files are in the run's folder.
        Answer coordinates use the player's start frame so they can go straight into a way file."""
        if self.plan_ask is None or self.planner is None or self.frame is None or self.unit_at is None:
            return
        told = self.take_asked() if os.path.exists(self.plan_ask) else []
        for number, words in list(self.plan_asked):
            a = self.planner.take(number)
            if a is None:
                continue
            self.plan_asked.remove((number, words))
            told.append("%s: %s; %s long, %s s: %s" % (
                words, "whole" if a.get("whole") else "%s, %s short of it" % (a.get("why"), a.get("left")),
                a.get("length"), a.get("seconds"), "  ".join(
                    "%.2f %.2f %.2f%s" % (tuple(self.frame_place(q)) + ("" if how == "walk" else " (%s)" % how,))
                    for *q, how in a.get("way") or [])))
        if told:
            with open(os.path.join(os.path.dirname(self.plan_ask), PLAN_TOLD), "a") as f:
                f.write("".join(line + "\n" for line in told))

    def take_asked(self):
        """Submits requests for ways from PLAN_ASK to the planner and returns any errors.
        Deletes the file after reading it and considers only the first PLAN_ASKS nonblank lines."""
        with open(self.plan_ask) as f:
            lines = [line.split() for line in f if line.strip()]
        os.unlink(self.plan_ask)
        wrong = []
        for words in lines[:PLAN_ASKS]:
            try:
                start, goal = words
                at = self.plan_start(start)
                number = self.planner.ask(dict(self.plan_place(goal), **{"from": at}))
                if number is None:
                    raise ValueError(self.planner.problem)
                self.plan_asked.append((number, " ".join(words)))
            except (ValueError, TypeError) as e:
                wrong.append("%s: not asked (%s)" % (" ".join(words), e))
        return wrong

    # ---- the goals: the volumes the level's story leads through

    def goals(self):
        """Return the goal groups in file order, or [] if none apply.
        Each group lists alternative volume numbers or contains one structure goal ("sN" or "sN/V").
        The group order takes priority over distance."""
        return self.ways["goals"] if self.ways and not self.ways_off else []

    def tell_goals(self, second):
        """A row for each goal's box and each that changes the structure, once a level: where it is, in the start frame."""
        if self.goals_told or self.frame is None or not self.goals():
            return
        self.goals_told = True
        rows = [("volume %d changes the structure from %d to %d" % (r["volume"], r["from"], r["to"]), r["volume"])
                for r in self.structure_rows()]
        rows += [("goal %d, volume %d" % (k + 1, v), v) for k, group in enumerate(self.goals()) for v in group
                 if not isinstance(v, str)]
        for name, vol in rows:
            box = self.read_box(vol)
            if box_parts(box) is not None:
                self._row(second, "%s: its middle at %.1f %.1f %.1f, %s" % (
                    (name,) + tuple(self.frame_place(box_centre(box))) +
                    (" by ".join("%.1f" % e for e in box["volume extents"]),)), None)

    def goal_rank(self, vol):
        """Which of the goals volume VOL is of, from 0; None for none."""
        for k, group in enumerate(self.goals()):
            to, by = structure_goal(group)
            if vol in group or to is not None and by in (None, vol) and any(
                    r["volume"] == vol and r["to"] == to for r in self.structure_rows()):
                return k
        return None

    def goals_stood_in(self, at, tests, r):
        """Advance from rank AT past consecutive goals the unit stands in if no eligible wait asks for
        them and a later goal has a wait. AT may be None. Return -1 if no goal counts as done."""
        at, goals = -1 if at is None else at, self.goals()
        asked = set(vol for script, vol in self.goal_waits(tests) if self.waiting((script, vol)))
        u = r.get("unit centre") if r else None
        while u is not None and at + 1 < len(goals) and any((self.goal_rank(v) or 0) > at + 1 for v in asked) and \
                not any(v in asked for v in goals[at + 1]):
            inside = next((v for v in goals[at + 1] if isinstance(v, int) and self.in_box(v, u)), None)
            if inside is None:
                break
            at += 1
            self._row(r["second"], "the unit stands in volume %d, and no script asks for it any more while one asks for a "
                                   "later goal: that goal is done" % inside, r)
        return at

    def goal_waits(self, waits):
        """Keep waits for unfinished volume goals, or all WAITS if the file lists no goals.
        A "once" volume is done when it or a later volume goal passes. An "over" rule uses script globals
        to recognise a goal completed before the run began from a save."""
        goals, waits = self.goals(), list(waits or [])
        if not goals:
            return waits
        passed, once = [v for _, v in self.passed], self.ways["once"]
        last_passed = last_passed_rank(goals, passed)
        done = [v for k, group in enumerate(goals[:last_passed + 1]) for v in group
                if v in once and (k < last_passed or v in passed)]
        waiting = {vol for _, vol in waits}
        done += [v for v, rule in self.ways["overs"].items() if v in waiting and self.globals_hold(rule["tests"])]
        return [(script, vol) for script, vol in waits if vol not in done and any(vol in group for group in goals)]

    def goal_change(self, threads):
        """Return (rank, script, volume, row) for the next structure change, or None.
        For "sN", take a step toward a higher structure index without passing N.
        For "sN/V", require the change to N through V. This can lead back to an earlier structure.
        Try it when it directly follows the highest passed volume goal or the unit is near V's way.
        Also try it if it is first and no volume goal has passed.
        Skip it if the current structure is N or a later volume goal has passed.
        When no row leads on to an "sN" that is still to be reached, return None and try no later goal.
        The script number is -1 if no thread tests the structure index."""
        now_at = self.structure_now()
        if now_at is None:
            return None
        goals, passed = self.goals(), [v for _, v in self.passed]
        done = last_passed_rank(goals, passed)
        for k, group in enumerate(goals):
            to, by = structure_goal(group)
            if to is None or by is None and to <= now_at or by is not None and (
                    to == now_at or k < done or k != done + 1 and not self.by_way_to(by)):
                continue
            for r in self.structure_rows():
                if r["from"] == now_at and (now_at < r["to"] <= to if by is None else (r["to"], r["volume"]) == (to, by)):
                    asks = [t.script for t in threads or [] if t.expression and expr_calls(t.expression) & set(LEVEL_GO_ON)]
                    return k, asks[0] if asks else -1, r["volume"], dict(r, wanted=to, priority_penalty=0)
            if by is None:
                return None
        return None

    def by_way_to(self, vol):
        """Whether the unit is by the file's own way to volume VOL."""
        return self.unit_at is not None and vol in self.ways["ways"] and self.way_near(vol, None, self.unit_at) is not None

    # ---- what the way file holds back

    def held(self, script, vol, count, second):
        """Whether the way file holds the walk to volume VOL: until its script globals read as asked, or its most seconds
        have gone. The player stands meanwhile."""
        ways = self.ways_here(count)
        rule = ways["holds"].get(vol) if ways else None
        if rule is None or (script, vol) in self.held_done:
            return False
        h = self.hold
        if h is None or (h["script"], h["volume"]) != (script, vol) or h["to"] is not None:
            h = self.hold = self.rule_note(script, vol, rule, second)
            h["read"] = None
            if len(self.holds) < NOTES_KEPT:
                self.holds.append(h)
            self._row(second, "script %d waits for volume %d: the way file holds the walk until %s (%.0f s at most); standing" %
                      (script, vol, " and ".join(h["tests"]), rule["most"]), None)
        ok, h["read"] = self.globals_read(rule["tests"])
        read = ", ".join("-" if v is None else str(v) for v in h["read"])
        if ok:
            why = "its globals read as asked (%s)" % read
        elif second - h["from"] >= rule["most"]:
            why = "held %.0f s (its globals read %s)" % (second - h["from"], read)
        else:
            return True
        h["to"], h["why"] = round(second, 1), why
        self.held_done.add((script, vol))
        self._row(second, "the hold on volume %d ends: %s" % (vol, why), None)
        return False

    @staticmethod
    def rule_note(script, vol, rule, second):
        """The note of a wait that a rule of the way file puts off."""
        return {"script": script, "volume": vol, "from": round(second, 1), "to": None, "why": None, "most": rule["most"],
                "tests": ["global %d %s %d" % t for t in rule["tests"]]}

    def too_early(self, script, vol, second):
        """Return True while an "after" rule defers this wait and lets the player pursue other waits.
        The delay ends when the global tests pass or the time limit expires.
        Ignore the rule for a volume the player has passed. Another script may ask for it after
        the globals reset."""
        rule = self.rules("afters").get(vol)
        if rule is None or vol in self.went or vol in [v for _, v in self.passed] or self.past_by_way(vol):
            return False
        ok, _ = self.globals_read(rule["tests"])
        note = self.early.get((script, vol))
        if note is None:
            if ok:
                return False
            note = self.early[(script, vol)] = self.rule_note(script, vol, rule, second)
            if len(self.earlies) < NOTES_KEPT:
                self.earlies.append(note)
            self._row(second, "script %d waits for volume %d: too early by the way file until %s (%.0f s at most); the other "
                              "waits first" % (script, vol, " and ".join(note["tests"]), rule["most"]), None)
        if note["to"] is None and (ok or second - note["from"] >= rule["most"]):
            note["why"] = "its globals read as asked" if ok else "waited %.0f s" % (second - note["from"])
            note["to"] = round(second, 1)
            self._row(second, "the wait for volume %d may be gone for: %s" % (vol, note["why"]), None)
        return note["to"] is None

    def end_holds(self, why, second):
        """No wait is held or too early any more."""
        for note in ([self.hold] if self.hold is not None else []) + list(self.early.values()):
            if note["to"] is None:
                note["to"], note["why"] = round(second, 1), why
        self.hold, self.held_done, self.early = None, set(), {}

    # ---- the ways against the place of the unit

    def way_places(self, vol):
        """The places of the file's own way to volume VOL, in the world: an empty list where the file has no way there."""
        return [frame_to_world(self.frame, q) for q in self.ways["ways"].get(vol) or ()]

    def way_distance(self, vol, u):
        """Return the horizontal distance from U to the nearest place of VOL's way within WAY_HIGH of its height.
        Return infinity if there is none. Only the listed places count, not the legs between them."""
        return min((flat(u, w) for w in self.way_places(vol) if abs(u[2] - w[2]) <= WAY_HIGH), default=math.inf)

    def past_by_way(self, vol):
        """Whether a run from a kept save that has passed no wait yet stands past volume VOL.
        The unit must be within WAY_JOIN of a way that leads on from VOL's and nearer to it than to VOL's own."""
        u = self.unit_at
        if not self.resumed or self.passed or not self.ways or self.ways_off or self.frame is None or u is None:
            return False
        on = min((self.way_distance(v, u) for v in self.ways["ways"]
                  if v != vol and vol in self.linked_way(v, self.ways)[1]), default=math.inf)
        return on <= WAY_JOIN and on < self.way_distance(vol, u)

    @staticmethod
    def linked_way(vol, ways):
        """Join the ways that lead into the way to VOL. Return (places, volume numbers).
        Places are in walking order in the start frame. Volume numbers run backwards, starting with VOL."""
        places, linked = list(ways["ways"][vol]), [vol]
        while True:
            before = next((v for v, q in sorted(ways["ways"].items()) if v not in linked and q and
                           flat(q[-1], places[0]) <= WAY_LINK and abs(q[-1][2] - places[0][2]) <= WAY_HIGH), None)
            if before is None:
                return places, linked
            places, linked = list(ways["ways"][before]) + places, linked + [before]

    def way_near(self, vol, count, u):
        """How far the unit at U is (flat) from the way file's own way to volume VOL; None when that is more than WAY_JOIN,
        or there is no such way. The ways linked before it do not count. They can reach back to the level's first rooms."""
        ways = self.ways_here(count)
        if not ways or not ways["ways"].get(vol) or self.frame is None or u is None:
            return None
        near = self.way_distance(vol, u)
        return near if near <= WAY_JOIN else None

    def way_through(self, vol, through, u):
        """Return True if the unit at U, on its way to VOL, still has the way to THROUGH before it or is on it.
        The place of the linked way nearest U within WAY_HIGH of its height decides. Return False if there is no such
        place, or if the way to THROUGH does not lead into VOL's."""
        if not self.ways or self.ways_off or self.frame is None or vol not in self.ways["ways"]:
            return False
        places, linked = self.linked_way(vol, self.ways)
        if through not in linked[1:]:
            return False
        end = sum(len(self.ways["ways"][v]) for v in linked[linked.index(through):])
        near = [(flat(u, w), k) for k, w in enumerate(frame_to_world(self.frame, q) for q in places)
                if abs(u[2] - w[2]) <= WAY_HIGH]
        return bool(near) and min(near)[1] < end
