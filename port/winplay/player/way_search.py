"""port/winplay/player/way_search.py: the grid that a way to a volume's box is searched on by trying it.

A flat grid of cells, in floors of one height, both counted from the place the search began at. A place is (i, j, floor). The
unit's steps from place to place fill in what is known: where it has stood, which steps failed, and where one that worked
led. plan() gives the cheapest way from a place to the nearest one inside the box: a step into a cell never stood in may lead
to that cell on the same floor, or, a little dearer, on the floor above or below, by stairs not found yet."""

import heapq
import math

from winplay.geometry import cross, flat, volume_centre, volume_local
from winplay.player.common import LEVEL_CELL

SEARCH_REACH = 48               # the grid reaches so many cells each way from the first
SEARCH_DOUBT = 2.0              # a cell costs so much more to plan through for each step into it that failed
SEARCH_SIDES = 3                # one that no step got into from so many cells is solid
SEARCH_MARGIN = 0.5             # the cells to get to have their middles so far inside the box's footprint, or a quarter of it
FLOOR_HIGH = 1.0                # how high the floors are,
SEARCH_FLOORS = 12              # and how many of them above and below the first the box can be on
SEARCH_CLIMB = 1.0              # what a step planned to lead a floor up or down costs more
FINE_SETTLE = 0.5               # what a straight step into a cell with a failed step is cheaper by, in the finer grid
STEPS = ((1, 0), (0, 1), (-1, 0), (0, -1), (1, 1), (-1, 1), (-1, -1), (1, -1))


class WaySearch:
    """The grid. ORIGIN: the middle of its cell (0, 0) on floor 0; POSITION, FORWARD, UP, EXTENTS: the box; AVOID: [(x, y,
    r)], the circles kept out of. The finer grid has only the cells NEAR the box's footprint, and with EVERY_SIDE a cell is
    solid only once the step from every cell beside it that was stood in has failed."""

    def __init__(self, origin, position, forward, up, extents, cell=LEVEL_CELL, reach=SEARCH_REACH, floor=FLOOR_HIGH,
                 near=None, climb=SEARCH_CLIMB, every_side=False, avoid=()):
        self.origin, self.height = (origin[0], origin[1]), origin[2] if len(origin) > 2 else 0.0
        self.cell, self.reach, self.floor, self.climb = float(cell), int(reach), float(floor), float(climb)
        self.box = (list(position), list(forward), list(up), list(extents))
        self.middle = volume_centre(position, forward, up, extents)
        self.near, self.every_side = near, bool(every_side)
        self.round = None if near is None else near + 0.5 * math.hypot(extents[0], extents[1])
        self.avoid = [tuple(c) for c in avoid]
        self.cells = {}             # each cell asked about: whether it is one of the grid's
        self.visited = set()        # the places the unit has stood in
        self.cols = {}              # a cell: the floors it has stood on there
        self.shut = set()           # the steps that failed: (from place, to cell)
        self.fails = {}             # a place never stood in: the places a step into it failed from
        self.known = {}             # a step that worked: the place it led to
        self.not_goal = set()       # the places in the footprint that turned out not to be in the box
        self.tries = {}             # the pushes at a step so far
        self.forgiven, self.plans, self.failed, self.steps = 0, 0, 0, 0
        self.low = self.high = 0.0  # the unit's height below and above the first floor's, at the most
        self.goals = self.goal_cells()
        self.floors = self.goal_floors()
        self.span = (min([0] + self.floors) - 1, max([0] + self.floors) + 1)

    # ---- the grid

    def cell_of(self, point):
        return tuple(int(math.floor((point[k] - self.origin[k]) / self.cell + 0.5)) for k in (0, 1))

    def place_of(self, point):
        z = (point[2] - self.height) if len(point) > 2 else 0.0
        return self.cell_of(point) + (int(math.floor(z / self.floor + 0.5)),)

    def middle_of(self, cell):
        return [self.origin[k] + cell[k] * self.cell for k in (0, 1)]

    def within(self, cell):
        """Whether CELL is one of the grid's."""
        if cell not in self.cells:          # (a plan asks thousands of times, and every step plans anew)
            middle = self.middle_of(cell)
            self.cells[cell] = abs(cell[0]) <= self.reach and abs(cell[1]) <= self.reach and \
                not any(flat(middle, c) <= c[2] for c in self.avoid) and \
                (self.round is None or flat(middle, self.middle) <= self.round)
        return self.cells[cell]

    def goal_cells(self):
        """The cells whose middles are inside the box's footprint; the one of its own middle when the box is smaller than
        that."""
        position, forward, up, extents = self.box
        left = cross(up, forward)
        corners = [[position[k] + a * extents[0] * forward[k] + b * extents[1] * left[k] for k in (0, 1)]
                   for a in (0.0, 1.0) for b in (0.0, 1.0)]
        low, high = (self.cell_of([f(c[k] for c in corners) for k in (0, 1)]) for f in (min, max))
        margin = [min(SEARCH_MARGIN, extents[k] / 4.0) for k in (0, 1)]
        got = set()
        for i in range(max(low[0], -self.reach), min(high[0], self.reach) + 1):
            for j in range(max(low[1], -self.reach), min(high[1], self.reach) + 1):
                local = volume_local(self.middle_of((i, j)) + [self.middle[2]], position, forward, up)
                if all(margin[k] < local[k] < extents[k] - margin[k] for k in (0, 1)):
                    got.add((i, j))
        own = self.cell_of(self.middle)
        return got or ({own} if self.within(own) else got)

    def goal_floors(self):
        """The floors on which the unit's centre is between the box's bottom and top; for a box that does not stand upright
        only the first."""
        position, forward, up, extents = self.box
        if abs(up[2]) < 0.5:
            return [0]
        at = volume_local([self.middle[0], self.middle[1], self.height], position, forward, up)[2]
        got = []
        for k in range(-SEARCH_FLOORS, SEARCH_FLOORS + 1):
            low, high = sorted(at + (k + half) * self.floor * up[2] for half in (-0.5, 0.5))
            if low < max(0.1, extents[2] - 0.1) and high > 0.1:
                got.append(k)
        return got

    def is_goal(self, place):
        return place[:2] in self.goals and place[2] in self.floors and place not in self.not_goal

    # ---- what the steps have shown

    def stood_in(self, cell, floor):
        """The floors by FLOOR that the unit has stood on in CELL."""
        return [k for k in self.cols.get(cell, ()) if abs(k - floor) <= 1]

    def stand(self, point):
        """The unit stands at POINT: its place, now visited."""
        place = self.place_of(point)
        self.visited.add(place)
        self.cols.setdefault(place[:2], set()).add(place[2])
        if len(point) > 2:
            self.low, self.high = min(self.low, point[2] - self.height), max(self.high, point[2] - self.height)
        return place

    def fail(self, a, cell):
        """A step from place A toward CELL failed."""
        self.failed += 1
        self.shut.add((a, cell))
        self.shut.add(((cell[0], cell[1], a[2]), a[:2]))
        if not self.stood_in(cell, a[2]):
            self.fails.setdefault((cell[0], cell[1], a[2]), set()).add(a)

    def led(self, a, place):
        """A step from place A led to PLACE, in the cell it was for."""
        self.known[(a, place[:2])] = place
        self.tries.pop((a, place[:2]), None)

    def forgive(self):
        """Every failed step may be tried again."""
        self.forgiven += 1
        self.shut, self.fails, self.tries = set(), {}, {}

    def solid(self, place):
        """Whether a place is taken for a wall."""
        fails = self.fails.get(place, ())
        if place in self.visited or not fails:
            return False
        if not self.every_side:
            return len(fails) >= SEARCH_SIDES
        tried = set(a[:2] for a in fails)
        beside = [(place[0] + dx, place[1] + dy) for dx, dy in STEPS]
        return not any(c not in tried and self.stood_in(c, place[2]) for c in beside)

    def doubt(self, place, straight=False):
        """What a place costs more for the steps into it that failed. In the finer grid a STRAIGHT step into it is even a
        little cheaper than one into a fresh cell: it settles what the place is while the unit is by it."""
        n = len(self.fails.get(place, ()))
        if self.every_side and n:
            return -FINE_SETTLE if straight else SEARCH_DOUBT
        return SEARCH_DOUBT * n

    # ---- the plan

    def steps_from(self, n):
        """The steps planned from place N: [(place, cost)]."""
        got, floor, fails = [], n[2], self.fails
        fresh = [(floor + dk, self.climb if dk else 0.0) for dk in (0, 1, -1) if self.span[0] <= floor + dk <= self.span[1]]
        for dx, dy in STEPS:
            c, across = (n[0] + dx, n[1] + dy), bool(dx and dy)
            if not self.within(c) or (n, c) in self.shut or \
                    across and fails and self.solid((c[0], n[1], floor)) and self.solid((n[0], c[1], floor)):
                continue                # (no way between the corners of two solid cells)
            stood = self.stood_in(c, floor) if c in self.cols else None
            if (n, c) in self.known:
                ends = [(self.known[(n, c)], 0.0)]
            elif stood:
                ends = [(c + (min(stood, key=lambda k: abs(k - floor)),), 0.0)]
            else:
                ends = [(c + (k,), more) for k, more in fresh]
            for place, more in ends:
                if place not in fails:  # (nearly every place: none is solid or in doubt before a step into it has failed)
                    got.append((place, (1.4142 if across else 1.0) + more))
                elif not self.solid(place):
                    got.append((place, (1.4142 if across else 1.0) + more + self.doubt(place, not across)))
        return got

    def plan(self, start):
        """The way from the place START to the nearest place inside the box: [START, the next place, ...], START alone when
        it is one, None when there is no way."""
        self.plans += 1
        if not any((c[0], c[1], k) not in self.not_goal for c in self.goals for k in self.floors):
            return None
        half = 0.5 * math.hypot(self.box[3][0], self.box[3][1])
        low, high = min(self.floors), max(self.floors)

        away = {}                       # a cell: the steps from it to the box at the least

        def ahead(n):
            """No more than the way from the place N on costs."""
            cell = n[:2]
            if cell not in away:
                away[cell] = max(0.0, flat(self.middle_of(cell), self.middle) - half) / self.cell
            return max(away[cell], low - n[2], n[2] - high)
        best, came, done = {start: 0.0}, {}, set()
        heap = [(ahead(start), 0.0, start)]
        while heap:
            _, cost, n = heapq.heappop(heap)
            if n in done:
                continue
            done.add(n)
            if self.is_goal(n):
                way = [n]
                while way[-1] in came:
                    way.append(came[way[-1]])
                return way[::-1]
            for place, more in self.steps_from(n):
                if place not in done and cost + more < best.get(place, 1e18):
                    best[place], came[place] = cost + more, n
                    heapq.heappush(heap, (cost + more + ahead(place), cost + more, place))
        return None

    def summary(self):
        return {"cell": self.cell, "floor": self.floor, "near": self.near, "steps": self.steps, "failed": self.failed,
                "cells": len(self.visited), "shut": len(self.shut) // 2, "solid": sum(1 for c in self.fails if self.solid(c)),
                "forgiven": self.forgiven, "plans": self.plans, "floors": list(self.floors), "avoided": len(self.avoid),
                "floors stood on": sorted(set(n[2] for n in self.visited)),
                "height": [round(self.low, 2), round(self.high, 2)]}
