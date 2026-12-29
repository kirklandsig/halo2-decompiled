"""port/winplay/player/way_search.py: plan a path to a trigger volume and learn from the unit's actual steps.

A cell is a horizontal grid position (i, j). A place is (i, j, floor). Both are relative to the search origin.
The grid records visited places, failed steps and where successful steps led. An unexplored step can lead to
the same floor or, at extra cost, one floor up or down. This lets the search try stairs it has yet to find."""

import heapq
import math

from winplay.geometry import BoxParts, cross, flat, volume_centre, volume_local
from winplay.player.common import LEVEL_CELL

SEARCH_REACH = 48               # the grid reaches so many cells each way from the first
SEARCH_DOUBT = 2.0              # extra cost per failed approach on the wide grid, or of a diagonal one on the fine grid
SEARCH_SIDES = 3                # failed approaches needed to mark an unvisited place solid on the wide grid
SEARCH_MARGIN = 0.5             # inset for goal cell centres, capped at a quarter of each box dimension
GOAL_HEIGHT_MARGIN = 0.1        # vertical inset from the bottom and top of the box
FLOOR_HIGH = 1.0                # default distance between floors
SEARCH_FLOORS = 12              # floors to check above and below the origin for the goal
DIAGONAL_COST = 1.4142          # distance across a cell in units of a straight step
SEARCH_CLIMB = 1.0              # extra cost for a possible change of floor on an unexplored step
UNREACHED_COST = 1e18           # initial cost of a place before the search finds a path to it
FINE_SETTLE = 0.5               # discount for a straight approach to a disputed place on the fine grid
STEPS = ((1, 0), (0, 1), (-1, 0), (0, -1), (1, 1), (-1, 1), (-1, -1), (1, -1))


class WaySearch:
    """The grid the player uses to find a way into a trigger volume by trying steps from place to place.
    ORIGIN centers the starting cell. AVOID excludes circles. NEAR limits the grid to cells no farther than this from
    the circle around the box. None sets no such limit. EVERY_SIDE takes a place for solid only after failed approaches
    from all visited neighbors at nearby heights. searching.py makes two grids: the wide one with neither NEAR nor
    EVERY_SIDE, and the fine one with both."""

    def __init__(self, origin, position, forward, up, extents, cell=LEVEL_CELL, reach=SEARCH_REACH, floor=FLOOR_HIGH,
                 near=None, climb=SEARCH_CLIMB, every_side=False, avoid=()):
        self.origin, self.height = (origin[0], origin[1]), origin[2] if len(origin) > 2 else 0.0
        self.cell, self.reach, self.floor, self.climb = float(cell), int(reach), float(floor), float(climb)
        self.box = BoxParts(list(position), list(forward), list(up), list(extents))
        self.middle = volume_centre(position, forward, up, extents)
        self.near, self.every_side = near, bool(every_side)
        self.radius = None if near is None else near + 0.5 * math.hypot(extents[0], extents[1])
        self.avoid = [tuple(c) for c in avoid]
        self.cells = {}             # each cell asked about: whether it is one of the grid's
        self.visited = set()        # the places the unit has stood in
        self.visited_floors = {}    # a cell: the floors it has stood on there
        self.shut = set()           # failed steps and their reverses: (from place, to cell)
        self.fails = {}             # a place: where steps into it failed before the unit stood there or nearby in height
        self.known = {}             # a step that worked: the place it led to
        self.not_goal = set()       # the places in the footprint that turned out not to be in the box
        self.tries = {}             # the pushes at a step so far
        self.forgiven, self.plans, self.failed, self.steps = 0, 0, 0, 0
        self.low = self.high = 0.0  # the unit's height below and above the first floor's, at most
        self.goals = self.goal_cells()
        self.floors = self.goal_floors()
        # the lowest and the highest floor that an unexplored step may lead to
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
        if cell not in self.cells:          # (a plan asks thousands of times, and every step plans again)
            middle = self.middle_of(cell)
            self.cells[cell] = abs(cell[0]) <= self.reach and abs(cell[1]) <= self.reach and \
                not any(flat(middle, place) <= radius for *place, radius in self.avoid) and \
                (self.radius is None or flat(middle, self.middle) <= self.radius)
        return self.cells[cell]

    def goal_cells(self):
        """Find cells whose centres lie inside the footprint by the required margin.
        If none qualify, use the cell containing the box's centre if it belongs to the grid."""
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
        """Find floors whose height intervals overlap the interior of the box at its centre.
        Use floor 0 alone when the box's up axis is nearly horizontal."""
        position, forward, up, extents = self.box
        if abs(up[2]) < 0.5:
            return [0]
        at = volume_local([self.middle[0], self.middle[1], self.height], position, forward, up)[2]
        bottom = GOAL_HEIGHT_MARGIN
        top = max(bottom, extents[2] - GOAL_HEIGHT_MARGIN)
        got = []
        for k in range(-SEARCH_FLOORS, SEARCH_FLOORS + 1):
            low, high = sorted(at + (k + half) * self.floor * up[2] for half in (-0.5, 0.5))
            if low < top and high > bottom:
                got.append(k)
        return got

    def is_goal(self, place):
        return place[:2] in self.goals and place[2] in self.floors and place not in self.not_goal

    # ---- what the steps have shown

    def stood_in(self, cell, floor):
        """Return the floors visited in CELL that are at most one floor above or below FLOOR, including FLOOR itself."""
        return [k for k in self.visited_floors.get(cell, ()) if abs(k - floor) <= 1]

    def stand(self, point):
        """The unit stands at POINT: its place, now visited."""
        place = self.place_of(point)
        self.visited.add(place)
        self.visited_floors.setdefault(place[:2], set()).add(place[2])
        if len(point) > 2:
            self.low, self.high = min(self.low, point[2] - self.height), max(self.high, point[2] - self.height)
        return place

    def fail(self, a, cell):
        """Block the failed step from A to CELL and its reverse on the same floor.
        Count the failure against the destination only if the unit has never stood there or one floor away."""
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
        """Return the cost adjustment for failed approaches to PLACE.
        On the fine grid, favour a straight approach to check whether the place is passable. Penalise a diagonal one."""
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
            # Prefer the recorded landing, then the nearest visited floor within one floor of departure.
            # Otherwise try all plausible floors.
            stood = self.stood_in(c, floor) if c in self.visited_floors else None
            if (n, c) in self.known:
                ends = [(self.known[(n, c)], 0.0)]
            elif stood:
                ends = [(c + (min(stood, key=lambda k: abs(k - floor)),), 0.0)]
            else:
                ends = [(c + (k,), more) for k, more in fresh]
            distance = DIAGONAL_COST if across else 1.0
            for place, more in ends:
                cost = distance + more
                if place in fails:
                    if self.solid(place):
                        continue
                    cost += self.doubt(place, not across)
                got.append((place, cost))
        return got

    def plan(self, start):
        """Return a path of places from START to a candidate goal, including both ends.
        Return [START] if it is already a goal, or None if no path remains."""
        self.plans += 1
        if not any((c[0], c[1], k) not in self.not_goal for c in self.goals for k in self.floors):
            return None
        half = 0.5 * math.hypot(*self.box.extents[:2])
        low, high = min(self.floors), max(self.floors)

        away = {}                       # horizontal distance to the box's enclosing circle, in cells

        def ahead(n):
            """Estimate the remaining cost from N using the larger of the horizontal and vertical distances."""
            cell = n[:2]
            if cell not in away:
                away[cell] = max(0.0, flat(self.middle_of(cell), self.middle) - half) / self.cell
            return max(away[cell], low - n[2], n[2] - high)

        # Queue places by cost so far plus estimated cost to the goal. Keep predecessors to reconstruct the path.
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
                if place not in done and cost + more < best.get(place, UNREACHED_COST):
                    best[place], came[place] = cost + more, n
                    heapq.heappush(heap, (cost + more + ahead(place), cost + more, place))
        return None

    def summary(self):
        return {"cell": self.cell, "floor": self.floor, "near": self.near, "steps": self.steps, "failed": self.failed,
                "places": len(self.visited), "shut": len(self.shut) // 2, "solid": sum(1 for c in self.fails if self.solid(c)),
                "forgiven": self.forgiven, "plans": self.plans, "floors": list(self.floors), "avoided": len(self.avoid),
                "floors stood on": sorted(set(n[2] for n in self.visited)),
                "height": [round(self.low, 2), round(self.high, 2)]}
