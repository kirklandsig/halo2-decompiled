"""Choose the next trigger volume for the player to visit.

Start with Choosing.choose(). It gathers the possible waits, filters them and tries them in order.

A wait is a (script, volume) pair. The script may need the player inside or outside the volume, or it may
need a change of level structure that the volume triggers.

A stand is the time after a passed wait in which the unit stays for what that script does next (waits.py).
A hold comes from a "hold" line of the way file. The unit stands until script globals read as asked,
the time limit expires or the wait disappears (goals.py, held_wait()).

A hold takes priority. Otherwise the way file's goals determine the order, if it lists any. Without goals,
prefer ways near the unit and try the volumes they lead through first. Distance breaks ties."""

import collections

from winplay.geometry import box_centre, box_parts, flat
from winplay.player.common import VOLUME_NONE, WAY_ELSE

ROW_AFTER = 30.0        # seconds to defer structure changes ranked after the scripts' waits
DEFERRED_ROW_RANK = 2   # first rank after the volume tests when the file has no goals
WAY_AGAIN = 3           # retry limit for a skipped wait with a way in the file
LOADED = 0.95           # reload threshold before a save, as a fraction of the most rounds seen loaded

# Lower ranks come first. Without goals, a structure change that ended a script's stand has rank 0, a volume test 1
# and any other change 2. A change that brings the index no nearer to the one waited for adds 0.5.
# With goals, the rank is 1 plus the goal's index in the file. ROW is the structure table entry or None.
Wanted = collections.namedtuple("Wanted", "rank script volume row")
# NO_WAY penalises a missing nearby way only when there are no goals.
# NO_BOX marks an unreadable box. FAR is the horizontal distance to its centre, or zero if unreadable.
Choice = collections.namedtuple("Choice", "no_way rank no_box far script volume box row")


class Choosing:
    """The next wait chosen, and begun.
    A part of level.LevelAnswer. What self has that this file does not set comes from the rest of that class."""

    def fresh(self):
        self.went = {}                          # the volumes passed in this level: the game's tick then
        self.again = {}                         # how often a wait left alone was gone for again
        self.way_firsts = set()                 # the waits a nearby way put first, for the report
        self.distances = {}                     # each wait's box from the unit when first read, for the report
        self.trip = None                        # the note of the most recent wait, retained after it passes
        self.gone = 0                           # new reads of the scripts in a row in which nobody waits for it
        Choosing.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.passed, self.left = [], set()      # the waits passed since the last set back; those left alone

    def waiting(self, wait):
        """Return True if WAIT has not passed since the last reset and is not currently set aside."""
        return wait not in self.passed and wait not in self.left

    def held_wait(self, candidates, waits, second):
        """Return the wait that a "hold" line of the way file puts before any nearer one, or None.
        Keep the current hold while its wait is among all the scripts' WAITS.
        Look for a new hold only among the CANDIDATES for the next trip."""
        if self.hold is not None and self.hold["to"] is None:
            wait = (self.hold["script"], self.hold["volume"])
            if wait in waits:
                return wait
            self.hold["to"], self.hold["why"] = round(second, 1), "script %d no longer waits for volume %d" % wait
            _, vol = wait
            self._row(second, "the hold on volume %d ends: %s" % (vol, self.hold["why"]), None)
            self.hold = None
        holds = self.rules("holds")
        for wait in candidates:
            _, vol = wait
            if vol in holds and wait not in self.held_done and self.waiting(wait) and \
                    self.ways_here(self.read_box(vol).get("volume count")):
                return wait
        return None

    def wanted(self, candidates, waits, threads, second, held):
        """Every wait that could be gone for now."""
        goals = self.goals()
        if held is not None:
            return [Wanted(1, *held, None)]
        if goals:
            got = [Wanted(1 + self.goal_rank(vol), script, vol, None) for script, vol in self.goal_waits(waits)]
            change = self.goal_change(threads)
            if change is not None:
                rank, script, vol, row = change
                got.append(Wanted(1 + rank, script, vol, row))
            return got
        if waits is None:
            return []                   # (the scripts have not been read)
        got = [Wanted(1, script, vol, None) for script, vol in candidates]
        # (a row that leads away from the index waited for comes after the others)
        got += [Wanted((0 if first else DEFERRED_ROW_RANK) + 0.5 * row["priority_penalty"], script, vol, row)
                for script, vol, row, first in self.structure_waits(threads, second)]
        if self.trip is not None and self.trip.get("passed at") is not None and second - self.trip["passed at"] < ROW_AFTER:
            got = [w for w in got if w.row is None or w.rank < DEFERRED_ROW_RANK]
        return got

    def not_too_early(self, wanted, second, r):
        """Return (eligible waits, waits deferred by an "after" rule).
        Also exclude goals at or beyond the first deferred rank. Without goals, exclude lower-priority
        structure changes whose remaining way leads through a deferred wait's way."""
        late = [w for w in wanted if w.row is None and self.too_early(w.script, w.volume, second)]
        wanted = [w for w in wanted if w not in late]
        if late and self.goals():
            first_deferred_rank = min(v.rank for v in late)
            wanted = [w for w in wanted if w.rank < first_deferred_rank]
        elif late:
            wanted = [w for w in wanted if w.row is None or w.rank < DEFERRED_ROW_RANK or not any(
                self.way_through(w.volume, v.volume, r["unit centre"]) for v in late)]
        return wanted, late

    def choice(self, w, r):
        """A wanted wait with what decides its turn."""
        box = self.read_box(w.volume)
        far = flat(r["unit centre"], box_centre(box)) if box_parts(box) else None
        if far is not None and w.row is None:
            self.distances.setdefault((w.script, w.volume), round(far, 2))
        near = self.way_near(w.volume, box.get("volume count"), r["unit centre"]) is not None
        return Choice(0 if near or self.goals() else 1, w.rank, far is None, far or 0.0, w.script, w.volume, box, w.row)

    def left_alone_again(self, wanted, second, r):
        """Return a list with the first skipped wait eligible for another try, or None.
        The wait needs a route in the way file. With goals, the caller tries this only when
        there are no choices. Without goals, no choice may have a nearby route or a box
        within WAY_ELSE of the unit."""
        for w in wanted:
            wait = (w.script, w.volume)
            if wait not in self.left or wait in self.passed or self.again.get(wait, 0) >= WAY_AGAIN or \
                    w.volume not in self.rules("ways"):
                continue
            box = self.read_box(w.volume)
            if not self.ways_here(box.get("volume count")) or box.get("volume position") is None:
                continue
            self.again[wait] = self.again.get(wait, 0) + 1
            self.left.discard(wait)
            self._row(second, "script %d's volume %d gone for again (%d of %d times): the way file has a way to it, and no "
                              "other wait is within %g" % (wait + (self.again[wait], WAY_AGAIN, WAY_ELSE)), None)
            return [Choice(0, w.rank, False, flat(r["unit centre"], box_centre(box)), w.script, w.volume, box, w.row)]
        return None

    def in_turn(self, choices, second):
        """Sort CHOICES for the next attempt. Without goals, prefer nearby ways with fewer other
        choices whose nearby ways lead into them. Then compare rank, box availability and distance."""
        near = [c.volume for c in choices if c.no_way == 0]

        def through(c):
            if c.no_way or self.goals():
                return 0
            _, linked = self.linked_way(c.volume, self.ways)
            preceding = set(linked[1:])
            return sum(v in preceding for v in near)

        choices = sorted(choices, key=lambda c: (c.no_way, through(c), c.rank, c.no_box, c.far))
        if choices and choices[0].no_way == 0:
            first = choices[0]
            wait = (first.script, first.volume)
            if wait not in self.way_firsts and any(
                    c.no_way and (c.rank, c.no_box, c.far) < (first.rank, first.no_box, first.far) for c in choices[1:]):
                self.way_firsts.add(wait)
                self._row(second, "script %d's wait for volume %d goes first: the way file has a way to it near the unit, and "
                                  "none to the nearer wait%s" % (wait + ("s" if len(choices) > 2 else "",)), None)
        return choices

    def leave_if_unusable(self, c, second):
        """Return True after skipping a wait whose box is unreadable, out of range or on an unknown carrier."""
        count, thing = c.box.get("volume count"), c.box.get("volume object")
        if not box_parts(c.box) or count is not None and not 0 <= c.volume < count:
            why = "which cannot be read (of %s volumes)" % count
        elif thing is not None and thing != VOLUME_NONE and c.box.get("carried by") is None:
            why = "placed on an object (its object name %d)" % thing
        else:
            return False
        self.left.add((c.script, c.volume))
        self._row(second, "script %d tests volume %d, %s: left alone" % (c.script, c.volume, why), None)
        return True

    def choose(self, view, pad, now, second, r, threads, waits, own):
        """Chooses the player's next wait and returns True if it begins one. Otherwise handles a hold,
        a save or time between waits. WAITS contains the latest script waits, or None before the first read.
        After a stand, OWN contains the script's remaining waits if it has any, otherwise all the current waits."""
        self.reread_ways(second)
        self.ways_here(self.volume_total())     # (the level's own file, before its goals are asked for)
        if self.hold is not None and self.hold["to"] is None and waits is None:
            return False
        candidates = own or waits or []
        held = self.held_wait(candidates, waits or [], second)
        self.tell_goals(second)
        wanted, late = self.not_too_early(self.wanted(candidates, waits, threads, second, held), second, r)
        choices = [self.choice(w, r) for w in wanted if self.waiting((w.script, w.volume))]
        if not any(c.no_way == 0 or not c.no_box and c.far <= WAY_ELSE for c in choices):
            choices = self.left_alone_again(wanted, second, r) or choices
        if held is None and own is None and self.squad_first(threads, choices, second, r):
            return False
        for c in self.in_turn(choices, second):
            if self.leave_if_unusable(c, second):
                continue
            if self.held(c.script, c.volume, c.box.get("volume count"), second):
                return False
            if c.row is None and self.save_due(c.volume):
                if not self.load_step(view, pad, now, second, r, LOADED):
                    self.begin_save(view, pad, now, second, c.volume, r)
                return False
            self.begin_wait(c, second, r)
            return True
        self.nothing_to_go_for(view, pad, now, second, r, threads, waits, choices, late)
        return False

    def begin_wait(self, c, second, r):
        """The wait C is gone for from here on."""
        wait, box, extents = (c.script, c.volume), c.box, list(c.box["volume extents"])
        self.end_hunt("a wait is gone for", second)
        self.target, self.index, self.box, self.gone = wait, c.volume, box, 0
        self.forget_search()
        self.change, self.current_way, self.out_since, self.out_there = None, None, None, False
        self.centre, self.extents = box_centre(box), extents
        size = [round(e, 2) for e in extents]
        self.facts = {"count": box.get("volume count"), "extents": size,
                      "centre to the player": round(flat(r["point"], self.centre), 2)}
        # The trip to one wait and its outcome form one entry in the report's "hops" list.
        #   script, index, read at      the wait, and when it was chosen
        #   view at, began              when the player's own view was there, and the walk with it
        #   nearest, inside at, passed at     how near the unit came, when it was in the box, and when the wait had passed
        #   extents, distance           the box's size, and how far its middle was
        #   no way near, out, structure whether the wait ranks 1 or higher and lacks a nearby way that counts in the sort,
        #                               whether the unit has to be out of the box and the change of the level's
        #                               structure that it is for
        #   search, uses, dropped       the notes of its search and of its switches (switches.py), and when it was dropped (doors.py)
        #   through, through at         the volume it goes on to from the box, and since when (level.py, walking.py)
        self.trip = {"script": c.script, "index": c.volume, "read at": round(second, 1), "view at": None, "began": None,
                     "inside at": None, "passed at": None, "nearest": None, "extents": size,
                     "distance": round(flat(r["unit centre"], self.centre), 2)}
        self.hops.append(self.trip)
        self.state, self.chained, self.without_target_since = "scene", None, None
        if c.no_way and c.rank >= 1:
            self.trip["no way near"] = True
        box_text = "its box %s, %.2f away, flat" % (" by ".join("%.2f" % e for e in extents), self.trip["distance"])
        if c.row is not None:
            self.begin_change(c, second)
            self._row(second, "script %d waits on the level's structure index (now %d%s): row %d of the level's table changes "
                              "it to %d in volume %d (%s)" % (
                                  c.script, c.row["from"], "" if c.row.get("wanted") is None else
                                  ", compared with %d" % c.row["wanted"], c.row["row"], c.row["to"], c.volume, box_text), None)
            return
        out = wait in self.outs
        self._row(second, "script %d waits for volume %d (%s)%s" % (
            wait + (box_text, ": the player is to be out of it" if out else "")), None)
        if out:
            self.trip["out"] = True

    def nothing_to_go_for(self, view, pad, now, second, r, threads, waits, choices, late):
        """Choose what to do when the player cannot start another wait.
        End the turn if all choices were rejected. Otherwise continue the current route if possible.
        While an "after" rule delays a wait, hunt nearby enemies or look for them.
        With no delayed wait, seek safety, try the route again or wait for a squad to die."""
        if choices:
            return
        if self.current_way is not None and "through" in self.current_way and self.follow_through(view, pad, now, second, r):
            return
        if late:
            # as in a stand for a squad's end: the enemies in reach are gone for
            if self.credit_passed_wait(threads, waits, second, r):
                return
            if self.hunt is None:
                self.begin_hunt(second, r["unit centre"])
            if self.edge_stand(view, pad, now, second, r) or \
                    self.retreat_step(view, pad, now, second, r) or \
                    self.current_way is not None and "through" not in self.current_way and \
                    self.follow_way(view, pad, now, second, r) or \
                    self.sally_step(view, pad, now, second, r) or \
                    self.hunt_step(view, pad, now, second, r) or \
                    self.look_there(view, pad, now, second, r, [w.volume for w in late]):
                return
            self.look_round(view, pad, now, second, r, self.hunt["since"])
            return
        if self.passed and self.edge_stand(view, pad, now, second, r) or self.retreat_step(view, pad, now, second, r):
            return
        if waits is not None and not self.credit_passed_wait(threads, waits, second, r) and \
                not self.way_on_again(waits, second, r):
            self.stand_for_living(threads, second, r)
