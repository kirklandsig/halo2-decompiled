"""Search for a way to a trigger volume when a direct walk stalls.

Start with search_step(). It uses a WaySearch grid around the unit to choose the next cell
and aims a push at its center. judge_step() uses the resulting position to record which steps
work. Near a box on another floor, a finer grid helps find narrow stairs.

Before each search step, search_to_way() can end the search and rejoin a route from the way file."""

import math

from winplay.geometry import flat, frame_to_world
from winplay.player.common import LEVEL_FINE_REACH, WAY_HIGH
from winplay.player.way_search import WaySearch

SEARCH_BLOCKED = 2              # consecutive blocked walks that start a search
SEARCH_AFTER = 3                # consecutive walks below the minimum gain that start a search
SEARCH_MIN_GAIN = 0.1           # minimum progress toward the box center or a waypoint
SEARCH_GAIN = 0.3               # a step that misses its cell fails below this share of a free walk's gain
SEARCH_SLID = 0.75              # minimum share of the expected gain when the unit ends in a third cell
SEARCH_TRIES = 4                # and one whose cell the unit is not in after this many pushes
SEARCH_FORGIVE = 2              # with no way left, the failed steps are forgotten so often: what stood there may have moved
LEVEL_SEARCH_MOST = 1500.0      # seconds a search goes on at most; then that wait is left alone
CLIMB_DISTANCE = 0.1            # minimum horizontal movement for a step to count as a climb
CLIMB_RISE = 0.1                # minimum rise to try another step in the same direction toward a box above
LEVEL_FINE_CELL = 0.5           # the finer grid's cells; 0: no finer search (--level-fine)
LEVEL_FINE_FLOOR = 0.5          # and its floors
FINE_CLIMB = 3.0                # extra cost of a possible floor change on an unexplored step
FINE_BEGIN = 2.5                # add this to half the box's horizontal diagonal for the fine search radius at entry
LEVEL_FINE_MOST = 1200.0        # time limit for the fine search in seconds
TRAIL_MOST = 20000              # the places kept of where the unit stood during a search
# Distance to rejoin a way in the file, attempts per wait before a reset or route change, and seconds before trying.
SEARCH_TO_WAY, SEARCH_JOINS, SEARCH_JOIN_AFTER = 1.5, 2, 8.0


def required_gain(free):
    """Return the minimum progress toward a waypoint or grid cell for a free walk of length FREE."""
    return max(SEARCH_MIN_GAIN, SEARCH_GAIN * free)


def start_search_record(second, unit, center):
    """Start a report entry with the time and horizontal distance to the box center."""
    return {"from": round(second, 1), "to": None, "ended": None, "away": round(flat(unit, center), 2)}


class Searching:
    """Find a route to the trigger volume the current script wait requires."""

    def fresh(self):
        self.search_note, self.searches = None, []      # the search's record; every search's, for the report
        self.trail, self.fed = [], 0.0          # the places the unit was read at since it began; the newest read's second
        self.forget_search()
        Searching.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.search_joins = {}                  # how often a wait's search ended on the way file's way

    def forget_search(self):
        """Clear both search grids and reset the walk and climb progress for the current wait."""
        self.search, self.no_gain = None, 0     # the wide grid and consecutive walks below SEARCH_MIN_GAIN
        self.fine, self.fine_note = None, None  # the finer grid, and its record
        self.fine_over, self.fine_from = False, None    # whether it has ended for this wait; when it began
        self.climb_step = None                  # (grid, direction) of a step that raised the unit

    def search_wanted(self):
        return self.search is None and self.current_way is None and self.cell > 0 and bool(self.box) and (
            self.blocked >= SEARCH_BLOCKED or self.no_gain >= SEARCH_AFTER)

    def begin_search(self, second, r):
        box, u = self.box, r["unit center"]
        self.search = WaySearch(u, box["volume position"], box["volume forward"], box["volume up"], box["volume extents"],
                                self.cell, avoid=self.avoided())
        script, _ = self.target
        self.search_note = {"script": script, "index": self.index, **start_search_record(second, u, self.center)}
        self.searches.append(self.search_note)
        self.trip["search"] = self.search_note
        self.blocked = 0
        self.trail, self.fed = [], r["second"]
        self._row(second, "the straight walk gains nothing %.2f from volume %d's middle: a search for a way round begins "
                          "(cells %g wide, %d of them in the box, on %s)" % (
                              self.search_note["away"], self.index, self.cell, len(self.search.goals),
                              self.floors_text(self.search)), r)

    @staticmethod
    def floors_text(grid):
        return "floor%s %s" % ("" if len(grid.floors) == 1 else "s", ", ".join("%+d" % k for k in grid.floors) or "-")

    def end_search(self, why, second=None):
        if self.search is None:
            return
        self.end_fine(why, second)
        self.search_note["ended"] = why
        if second is not None:
            self.search_note["to"] = round(second, 1)
        self.search_note.update(self.search.summary())
        self.search = None

    def feed(self, samples):
        """Mark new position samples as visited on both active grids.
        A push can cross several cells between its start and end. Keep the trail for a later fine search."""
        if self.search is None:
            return
        col, newest = self.cols["unit center"], self.fed
        for second, v in reversed(samples):
            if second <= self.fed:
                break
            newest = max(newest, second)
            point = v[col]
            if point is None or self.back_at is not None and second < self.back_at:
                continue
            if len(self.trail) < TRAIL_MOST:
                self.trail.append(list(point))
            self.search.stand(point)
            if self.fine is not None:
                self.fine.stand(point)
        self.fed = newest

    def search_to_way(self, second, r):
        """End the search near a waypoint other than the last and try to join the file's way.
        Delay the attempt to avoid rejoining a way just abandoned. Skip volumes still marked in shut_out.
        Return True only if begin_way() installs a way to walk."""
        count, u = (self.box or {}).get("volume count"), r.get("unit center")
        ways = self.ways_here(count)
        if u is None or not ways or self.frame is None or \
                self.index in self.shut_out or self.search_joins.get(self.target, 0) >= SEARCH_JOINS or \
                second - self.search_note["from"] < SEARCH_JOIN_AFTER:
            return False
        places = self.way_places(self.index)[:-1]
        if not any(flat(u, q) <= SEARCH_TO_WAY and abs(u[2] - q[2]) <= WAY_HIGH for q in places):
            return False
        self.search_joins[self.target] = self.search_joins.get(self.target, 0) + 1
        self.end_search("the way file's way was come to", second)
        self.blocked = self.no_gain = 0
        self.begin_way(self.index, count, second, r)
        return self.current_way is not None

    def begin_fine(self, second, r):
        """The finer search begins where the unit stands. Its floors count from the height the wide search began at, and
        every place kept in the trail since then is one it has stood in. The grid reaches across the whole circle of
        LEVEL_FINE_REACH round the box, from wherever in it the unit stands."""
        box, u = self.box, r["unit center"]
        extents = box["volume extents"]
        reach = int(math.ceil((2.0 * LEVEL_FINE_REACH + math.hypot(extents[0], extents[1])) / self.fine_cell)) + 2
        self.fine = WaySearch([u[0], u[1], self.search.height], box["volume position"], box["volume forward"],
                              box["volume up"], extents, self.fine_cell, reach, LEVEL_FINE_FLOOR, LEVEL_FINE_REACH,
                              FINE_CLIMB, True, avoid=self.avoided())
        for point in self.trail:
            self.fine.stand(point)
        self.fine_from = second
        self.fine_note = start_search_record(second, u, self.center)
        self.search_note["fine"] = self.fine_note
        self._row(second, "the box is on another floor and the unit %.2f from its middle: a finer search begins (cells %g "
                          "wide, floors %g high, within %g of the box; the box on %s of it)" % (
                              self.fine_note["away"], self.fine_cell, LEVEL_FINE_FLOOR, LEVEL_FINE_REACH,
                              self.floors_text(self.fine)), r)

    def end_fine(self, why, second=None):
        """The finer search ends, either alone or with the wide one."""
        if self.fine is None:
            return
        self.fine_note.update(self.fine.summary())
        self.fine_note["ended"] = why
        if second is not None:
            self.fine_note["to"] = round(second, 1)
        self.fine, self.fine_over = None, True

    def world_circles(self, circles):
        """Move each (x, y, radius) circle from the way file's frame into the world."""
        result = []
        for x, y, radius in circles:
            wx, wy, _ = frame_to_world(self.frame, (x, y, 0.0))
            result.append((wx, wy, radius))
        return result

    def avoided(self):
        """The way file's avoided places for the volume gone for now, in the world: [(x, y, r)]."""
        ways = self.ways_here((self.box or {}).get("volume count"))
        if not ways or self.frame is None:
            return []
        return self.world_circles(ways["avoid"].get(self.index, []))

    def edge_holes(self):
        """The holes of the way file and, when by an edge, the avoided places of every volume of its "edges" lines.
        A plan to an enemy or a weapon gives steps inside them an extra cost."""
        ways, edges = self.ways, self.by_edges()
        if self.frame is None or not ways:
            return []
        holes = [(x, y, radius) for x, y, _, radius in ways["holes"]] if not self.ways_off else []
        holes += [q for v in sorted(edges or ()) for q in ways["avoid"].get(v, [])]
        return self.world_circles(holes)

    def plan_through(self, grid, here, name, second, r):
        """The way over a grid's cells from HERE; the failed steps are forgotten SEARCH_FORGIVE times before there is none."""
        way = grid.plan(here)
        while way is None and grid.forgiven < SEARCH_FORGIVE:
            grid.forgive()
            self._row(second, "%s has no way left: its %d failed steps forgotten (%d of %d times)" % (
                name, grid.failed, grid.forgiven, SEARCH_FORGIVE), r)
            way = grid.plan(here)
        return way

    def fine_way(self, second, r):
        """Return (the unit's place, the route of places) for the fine search, or None if no fine route applies.
        Each place gives a cell and its floor as (x, y, floor).
        Start near a box whose goal floors exclude floor zero, the starting floor of the wide search.
        Use the wide search while the unit is outside the fine grid. End the fine search when it runs
        out of routes or time."""
        u, floors = r["unit center"], self.search.floors
        if self.fine is None and not self.fine_over and self.fine_cell > 0 and floors and 0 not in floors and \
                flat(u, self.center) <= FINE_BEGIN + 0.5 * math.hypot(self.extents[0], self.extents[1]):
            self.begin_fine(second, r)
        if self.fine is None:
            return None
        here = self.fine.stand(u)
        if second - self.fine_from >= LEVEL_FINE_MOST:
            why = "no way found in %.0f s" % (second - self.fine_from)
            self._row(second, "the finer search ends: %s; the wide search goes on" % why, r)
            self.end_fine(why, second)
            return None
        if not self.fine.within(here[:2]):
            return None
        way = self.plan_through(self.fine, here, "the finer search", second, r)
        if way is None:
            self._row(second, "the finer search ends: no way left near the box; the wide search goes on", r)
            self.end_fine("no way left within %g of the box" % LEVEL_FINE_REACH, second)
            return None
        return here, way

    def search_step(self, view, pad, now, second, r):
        """One step of the search; the wait is left alone when there is no way left, or after LEVEL_SEARCH_MOST seconds."""
        grid, u = self.search, r["unit center"]
        here, way, why = grid.stand(u), None, None
        if second - self.search_note["from"] >= LEVEL_SEARCH_MOST:
            why = "no way found in %.0f s" % (second - self.search_note["from"])
        else:
            fine = self.fine_way(second, r)
            if fine is not None:
                grid, (here, way) = self.fine, fine
            else:
                way = self.plan_through(grid, here, "the search", second, r)
                if way is None:
                    why = "no way left within %d cells" % grid.reach
        if why is not None:
            self.left.add(self.target)
            self._row(second, "the search for a way to volume %d ends: %s; the wait is left alone" % (self.index, why), r)
            self.end_search(why, second)
            self.drop_wait()
            return
        if len(way) == 1:
            # The grid counts this place as a goal, but the unit is outside the box. Try another place.
            grid.not_goal.add(here)
            self.climb_step = None
            self._row(second, "in the box's footprint but not inside it (the unit's center at %s in its frame): another place "
                              "of it" % " ".join("%.2f" % x for x in self.last_local), r)
            return
        place = self.up_the_stair(grid, here, way[1])
        steps = len(way) - 1
        # When only one step remains, the chosen step also sets the destination floor.
        last = place if steps == 1 else way[-1]
        self.push_to_cell((view, pad, now, second, r), grid, here, place[:2], steps, last[2] - here[2])

    def up_the_stair(self, grid, here, planned):
        """Return the next place, continuing a climb toward a higher box if possible."""
        climb_step, self.climb_step = self.climb_step, None
        if climb_step is None or climb_step[0] is not grid or not grid.floors or min(grid.floors) <= here[2]:
            return planned
        dx, dy = climb_step[1]
        cell = (here[0] + dx, here[1] + dy)
        if not grid.within(cell) or (here, cell) in grid.shut or grid.solid((cell[0], cell[1], here[2])):
            return planned
        return cell[0], cell[1], here[2] + 1

    def push_to_cell(self, push, grid, here, cell, steps, floors):
        """Walk toward the chosen cell and report the remaining steps and change in floor."""
        grid.steps += 1
        self.walk_to(*push, grid.middle_of(cell),
                     "the level: a %sstep to cell %d,%d ({reads}, {left} to its middle, %d cells to go%s)" % (
                         "" if grid is self.search else "fine ", cell[0], cell[1], steps, "" if not floors else
                         ", %d floor%s %s" % (abs(floors), "" if abs(floors) == 1 else "s", "up" if floors > 0 else "down")),
                     least=2, step=(here, cell), grid=grid)

    def judge_step(self, step, grid, before, after, reads):
        """Record the outcome of STEP, a pair of starting place (x, y, floor) and target cell (x, y).
        Record the floor actually reached on success. Block a missed step after too many attempts or too little
        gain. A slide into a third cell must also gain at least SEARCH_SLID times the expected gain."""
        self.blocked = 0
        for other in (self.search, self.fine):
            if other is not None and other is not grid:
                other.stand(after)
        start_place, target_cell = step
        goal, there = grid.middle_of(target_cell), grid.stand(after)
        gain, free = self.gained_on(goal, before, after, reads)
        if flat(before, after) >= CLIMB_DISTANCE and after[2] - before[2] >= CLIMB_RISE:
            self.climb_step = (grid, (target_cell[0] - start_place[0], target_cell[1] - start_place[1]))
        if there[:2] == target_cell:
            grid.led(start_place, there)
            return
        key = start_place, target_cell
        tries = grid.tries[key] = grid.tries.get(key, 0) + 1
        if gain < required_gain(free):
            why = "%.2f nearer of %.2f" % (gain, free)
        elif there[:2] != start_place[:2] and gain < SEARCH_SLID * free:
            why = "a slide into cell %d,%d, %.2f nearer of %.2f" % (there[0], there[1], gain, free)
        elif tries >= SEARCH_TRIES:
            why = "not there in %d pushes" % tries
        else:
            return
        grid.fail(start_place, target_cell)
        self.rows[-1]["what"] += ": failed (%s)" % why
