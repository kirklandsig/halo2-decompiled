"""Find routes over one structure's floors and map the ground around a point.
Start with Search.way to find a route. It keeps step destinations clear of shut doors
and adds a cost near falls and places where the unit got stuck. Search.smooth replaces
stretches with straight walks. Grid.ground marks floors, walls and falls on a local map."""
import heapq
import math

import menu_fight
from driver.geometry import local

MOST = 900000           # stop expanding when this many places are done or barred
STEEP = 1.0             # rise per horizontal unit above which a walking climb over 0.5 costs extra
HELD = 30.0             # what a place that held the unit costs more
JUMP_PENALTY, STEEP_PENALTY = 3.0, 15.0
LIFT_RADIUS_SQUARED = 50                   # squared distance in grid columns, exclusive
LIFT_APPROACH_PENALTY, LIFT_RIDE_COST = 2.0, 3.0
EDGE_WEIGHT, FALL_WEIGHT = 0.15, 0.8       # extra cost per unit of the step's base cost
FALL_MAX_RISE, FALL_MAX_DROP = 1.3, 3.0    # nearby floors that count when scoring a fall
STEP_MARGIN = 0.4                          # clearance from shut doors and kill volumes
SHORTCUT_MARGIN = 0.3                      # clearance from shut doors alone
SHORTCUT_LIMIT = 50                        # exclusive upper bound on the route index difference
INITIAL_COST_LIMIT = 1e9                   # a first route to a place must cost less than this
SIDES = ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1))


def within(point, boxes, margin):
    """Whether a point lies in a box expanded by the margin on each side."""
    for box in boxes:
        at = local(point, box)
        if all(-margin <= at[k] <= box.extent[k] + margin for k in range(3)):
            return True
    return False


# ---- how far a point is from a goal: functions that give (the distance, whether the unit is there)


def off_box(box):
    """Return a function that measures how far a point is from the target area of a trigger volume.
    It returns the distance and whether the point is in that area. The area leaves a margin
    inside each side and below the top. It extends 0.01 units below the bottom."""
    size = box.extent
    pad = [min(0.3, size[0] / 4.0), min(0.3, size[1] / 4.0)]

    def left(point):
        at = local(point, box)
        out = [max(pad[k] - at[k], at[k] - size[k] + pad[k], 0.0) for k in (0, 1)]
        up = max(-0.01 - at[2], at[2] - size[2] + 0.1, 0.0)
        return math.hypot(*out) + up, not out[0] and not out[1] and not up
    return left


def off_point(goal, near):
    """Returns a function that tells the search how far a point is from the goal and whether it has arrived.
    A point qualifies if it is within near units horizontally and one unit vertically of the goal."""
    def left(point):
        far, up = math.dist(point[:2], goal[:2]), abs(point[2] - goal[2])
        return max(far - near, 0.0) + max(up - 1.0, 0.0), far <= near and up <= 1.0
    return left


class Grid(menu_fight.Ways):
    """One structure's floors on a grid. A place is (column x, column y, which of the column's floors)."""

    def __init__(self, mesh):
        menu_fight.Ways.__init__(self, mesh)
        self.falls = {}         # what deep() has worked out

    def around(self, column, reach, height, close):
        """Return the places within reach columns of the given column along each horizontal axis.
        Keep only floors whose height differs from height by less than close."""
        return [(x, y, i) for x in range(column[0] - reach, column[0] + reach + 1)
                for y in range(column[1] - reach, column[1] + reach + 1)
                for i, h in enumerate(self.mesh.floors.get((x, y), ())) if abs(h - height) < close]

    def wall_layers(self, z):
        """Return the mask of layers where a solid column blocks the unit standing at height z."""
        return self.mesh.layers(z + 0.3, z + 1.2)

    def deep(self, place):
        """Score the first gap in each of eight directions. Stop at a wall.
        Add 1 within two columns or 0.4 three or four columns away, counting diagonals as one step."""
        got = self.falls.get(place)
        if got is None:
            z, got, mesh = self.height(place), 0, self.mesh
            body = self.wall_layers(z)
            for dx, dy in SIDES:
                for k in (1, 2, 3, 4):
                    column = (place[0] + dx * k, place[1] + dy * k)
                    if mesh.solid.get(column, 0) & body:
                        break                       # (a wall)
                    if not any(-FALL_MAX_DROP <= h - z <= FALL_MAX_RISE for h in mesh.floors.get(column, ())):
                        got += 1.0 if k < 3 else 0.4
                        break
            self.falls[place] = got
        return got

    def floor_near(self, box, reach=4.0):
        """Return True if any floor is less than reach units from the volume's target area.
        Use the distance from off_box, which adds the horizontal and vertical distances."""
        left, size, cell, floors = off_box(box), box.extent, menu_fight.CELL, self.mesh.floors
        ends = [[box.corner[k] + box.forward[k] * a * size[0] + box.left[k] * b * size[1] + box.up[k] * c * size[2] for a in (0, 1)
                 for b in (0, 1) for c in (0, 1)]
                for k in (0, 1)]
        xs, ys = (range(int((min(e) - reach) // cell), int((max(e) + reach) // cell) + 1) for e in ends)
        return any(left(((x + 0.5) * cell, (y + 0.5) * cell, h))[0] < reach for x in xs for y in ys
                   for h in floors.get((x, y), ()))

    def ground(self, at, reach=5.0):
        """Map the ground around a point, one character per column. "." marks a floor from 1.5 below
        to 1.3 above the point. "o" marks a fall at least three columns wide in both directions.
        "#" marks a wall or a narrower gap."""
        size, z, mesh = menu_fight.CELL, at[2], self.mesh
        x, y, n = int(at[0] // size), int(at[1] // size), int(reach / size)
        body = self.wall_layers(z)

        def letter(column):
            if any(-1.5 <= h - z <= 1.3 for h in mesh.floors.get(column, ())):
                return "."
            return "#" if mesh.solid.get(column, 0) & body else "o"
        # (two columns more on each side: a fall is one where three by three columns have neither floor nor wall)
        rows = [[letter((x + dx, y + dy)) for dx in range(-n - 2, n + 3)] for dy in range(-n - 2, n + 3)]
        three = [(a, b) for a in range(3) for b in range(3)]
        wide = set((i + a, j + b) for i in range(2 * n + 3) for j in range(2 * n + 3)
                   if all(rows[i + a][j + b] == "o" for a, b in three) for a, b in three)
        inner = range(2, 2 * n + 3)
        return {"at": list(at), "corner": [(x - n) * size, (y - n) * size], "size": size,
                "rows": ["".join("#" if rows[i][j] == "o" and (i, j) not in wide else rows[i][j] for j in inner)
                         for i in inner]}


class Search:
    """Finds a route over one grid's floors. Step destinations avoid shut doors and kill volumes.
    Shortcuts may cross kill volumes.
    most_drop limits a single drop. most_cost limits the cost so far plus the estimated distance left
    so an unreachable goal need not send the search over the whole grid."""

    def __init__(self, grid, doors=(), kill=(), no_jumps=False, most_drop=math.inf, most_cost=math.inf):
        self.grid, self.doors, self.barred = grid, list(doors), list(doors) + list(kill)
        self.no_jumps, self.most_drop, self.most_cost = no_jumps, most_drop, most_cost
        self.worse = {}         # place -> what it costs more
        self.lifts = []         # the feet of the columns that carry upwards
        self.carried = {}       # place -> the steps that such a column makes from there

    def held_at(self, point):
        """Set the route penalty for places near the point where the unit got stuck.
        This makes the search favor another route."""
        column = self.grid.place(point, 3)
        for place in self.grid.around(column, 2, point[2], 1.0) if column else ():
            self.worse[place] = HELD

    def add_lift(self, foot, top):
        """Add a lift from foot to top. Only the center column carries the unit.
        Make nearby steps cost more and guard against dropping into the lift."""
        self.lifts.append(foot)
        low, high = self.grid.place(foot, 2), self.grid.place(top, 2)
        if not low:
            return
        z = self.grid.height(low)
        reach = math.isqrt(LIFT_RADIUS_SQUARED - 1)
        for place in self.grid.around(low, reach, z, 0.6):
            if 0 < (place[0] - low[0]) ** 2 + (place[1] - low[1]) ** 2 < LIFT_RADIUS_SQUARED:
                self.worse[place] = max(self.worse.get(place, 0.0), LIFT_APPROACH_PENALTY)
        for place in self.grid.around(low, 0, z, 0.5) if high else ():
            self.carried.setdefault(place, []).append((high, LIFT_RIDE_COST, "carried"))

    def way(self, start, left):
        """Return (route, goal reached, distance left). Each route step is (place, how it was reached).
        The function left comes from off_box or off_point. If the search stops short, return the route
        to the closest place expanded, or just the start if none was expanded."""
        grid, came, cost, done = self.grid, {start: (None, None)}, {start: 0.0}, set()
        nearest, _ = left(grid.point(start))
        closest = start
        # The heap ranks routes by cost plus distance left. nearest tracks distance left alone.
        heap = [(nearest, start)]
        while heap and len(done) < MOST:
            least, place = heapq.heappop(heap)
            if least > self.most_cost:
                break
            if place in done:
                continue
            done.add(place)
            far, there = left(grid.point(place))
            if there:
                return self.trail(came, place), True, 0.0
            if far < nearest:
                nearest, closest = far, place
            # (a climb is measured over the last few columns: stairs rise by whole steps, a rock face goes on rising)
            back = place
            for _ in range(3):
                before, _ = came[back]
                back = before or back
            for other, how, step_cost in self.steps_from(place, grid.point(back), done):
                point, candidate_cost = grid.point(other), cost[place] + step_cost
                if candidate_cost >= cost.get(other, INITIAL_COST_LIMIT):
                    continue
                if within(point, self.barred, STEP_MARGIN):
                    done.add(other)
                    continue
                cost[other], came[other] = candidate_cost, (place, how)
                to_go, _ = left(point)
                heapq.heappush(heap, (candidate_cost + to_go, other))
        return self.trail(came, closest), False, nearest

    def steps_from(self, place, base, done):
        """The steps that may be taken from a place to places not yet done, each as (place, how it is reached, its cost).
        base is where the way was a few steps before, from which a climb or a descent is measured."""
        grid = self.grid
        for other, length, how in grid.steps(place) + self.carried.get(place, []):
            if other in done or how == "jump" and self.no_jumps:
                continue
            point = grid.point(other)
            if how == "drop" and grid.height(place) - point[2] > self.most_drop:
                continue
            if how != "carried" and base[2] - point[2] > 1.0 and any(math.dist(point[:2], foot[:2]) < 1.0
                                                                     for foot in self.lifts):
                continue
            cost_per_unit = 1.0 + EDGE_WEIGHT * grid.edge(other) + FALL_WEIGHT * grid.deep(other)
            cost = length * cost_per_unit + self.worse.get(other, 0.0) + (JUMP_PENALTY if how == "jump" else 0.0)
            if how == "walk" and point[2] - base[2] > max(0.5, STEEP * math.dist(point[:2], base[:2])):
                cost += STEEP_PENALTY
            yield other, how, cost

    @staticmethod
    def trail(came, place):
        """The way that led to a place."""
        out = []
        while place is not None:
            before, how = came[place]
            out.append((place, how))
            place = before
        return out[::-1]

    def safe(self, found, i, k):
        """Return True if every interior sample of the shortcut has a floor, clears shut doors
        and has no greater fall risk than the highest on the route from i through k.
        The caller uses grid.straight to check that the unit can walk the line."""
        grid = self.grid
        a, b = grid.point(found[i][0]), grid.point(found[k][0])
        most = max(grid.deep(place) for place, _ in found[i:k + 1])
        n, z = int(math.dist(a[:2], b[:2]) / 0.2) + 1, a[2]
        for j in range(1, n):
            x, y = (a[m] + (b[m] - a[m]) * j / n for m in (0, 1))
            place = grid.place((x, y, z + 0.1), 0)
            if place is None or grid.deep(place) > most:
                return False
            z = grid.height(place)
            if within((x, y, z), self.doors, SHORTCUT_MARGIN):
                return False
        return True

    def smooth(self, found):
        """[(point, how it is reached: "walk", "drop", "jump" or "carried")] without the places that
        a straight walk passes."""
        out, i = [(found[0][0], "walk")], 0
        while i < len(found) - 1:
            j = i + 1
            if found[j][1] == "walk":
                for k in range(j + 1, min(len(found), i + SHORTCUT_LIMIT)):
                    if found[k][1] != "walk":
                        break
                    if self.grid.straight(found[i][0], found[k][0]) and self.safe(found, i, k):
                        j = k
            out.append(found[j])
            i = j
        return [(self.grid.point(place), how) for place, how in out]
