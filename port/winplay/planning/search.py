"""Find a low-cost route over the level's floors to a point or into a trigger volume.

Start with Planner.answer. It sends sight requests to Surfaces.sees. For a route, plan() searches one region,
search() finds a path through floor cells and shortened() combines short walking steps. If the route falls short,
by_way() tries to join a saved route when the caller supplies one.

A single distant surface can span millions of grid columns. Laying out a whole campaign level can take 10 GB.
Clip surfaces to a region around the start and goal, then try a wider region if the route falls short."""

import heapq
import math
import time

from winplay.geometry import flat, rotate_from_node, volume_centre, volume_inside
from winplay.planning.surfaces import Surfaces, bounds

UNIT_UP = 0.35          # the unit's center over its floor when the height found is outside the limits
UNIT_LEAST, UNIT_MOST = 0.1, 0.9        # a height over the floor outside these is a unit in the air
GOAL_FLOOR_OFFSET = 0.2      # height above the estimated floor to probe for a destination
BLOCKED_FLOOR_OFFSET = 0.1   # height to probe at a place that held the player
LEG = 2.0               # maximum horizontal distance when combining straight walking steps
INSIDE = 0.3            # a place this far inside the box's sides is taken before one at its edge
PLACES_MOST = 400000    # places looked at in one search
AVOID_COST = 25.0       # what a step inside an avoided place costs more
BLOCKED_COST = 6.0      # and one at a place that held the player
EDGE_COST = 0.12        # extra fraction of step cost per neighboring column without a matching floor
MARGINS = (10.0, 28.0)  # how far beyond the unit and the goal the laid out part reaches, flat
MARGIN_UP = 6.0         # and up and down
VIA_HIGH = 0.5          # maximum height difference between a saved point and the unit's centre on the chosen floor
CARRIED_LAID = 0.1      # rebuild the grid if a node's position or forward vector changes by more than this


def cut(points, low, high):
    """Clip the convex polygon POINTS to the x and y limits in LOW and HIGH.
    Interpolate the height of each new vertex. The height limits do not apply."""
    for k in (0, 1):
        for at, sign in ((low[k], 1.0), (high[k], -1.0)):
            got, a = [], points[-1] if points else None
            for b in points:
                da, db = sign * (a[k] - at), sign * (b[k] - at)
                if (da < 0.0) != (db < 0.0):
                    t = da / (da - db)
                    got.append([a[j] + t * (b[j] - a[j]) for j in range(3)])
                if db >= 0.0:
                    got.append(b)
                a = b
            points = got
    return points


class Planner(Surfaces):
    """Ways over the structure loaded now."""

    def forget(self):
        super().forget()
        self.ways, self.corners, self.laid = None, None, 0      # the part laid out, its corners, how many surfaces it has
        self.held = []                          # the places that held the player
        self.riding, self.riding_at = [], None  # the objects among what is laid out, and where they were then
        self.up = UNIT_UP                       # the unit's centre over its floor, as the last search found it

    def ride(self, on):
        """Include the moving surfaces of ON in the route search. Use none when ON is None.
        Keep the grid if the mesh count stays the same and each node's position and forward vector
        change by at most CARRIED_LAID. Otherwise take the surfaces as they are now, and discard the grid if any
        are in it or are to go into it."""
        carried = self.all_carried(on)
        at = [m for _, m, _ in carried]
        if self.riding_at is not None and len(at) == len(self.riding_at) and all(
                math.dist(a[10:13], b[10:13]) <= CARRIED_LAID and math.dist(a[1:4], b[1:4]) <= CARRIED_LAID
                for a, b in zip(at, self.riding_at)):
            return
        if at or self.riding:
            self.ways = None
        self.riding, self.riding_at = [(p, m, bounds(p, m)) for p, m, _ in carried], at

    def part(self, low, high):
        """Lay out the surfaces between the corners LOW and HIGH on a new grid and keep it in self.ways.
        Include the moving objects in self.riding, and charge extra at the places that held the player."""
        mesh, laid = self.source.Mesh(), 0
        mesh.low = math.floor(low[2]) - 1.0
        for corners, normal, matrix in self.faces(self.lots + self.riding, low, high):
            corners = cut(corners, low, high)
            if len(corners) < 3:
                continue
            if matrix is not None:
                normal = rotate_from_node(matrix, normal)
            laid += 1
            mesh.lay([(corners, normal)], None)
        mesh.stand()
        self.ways, self.corners, self.laid = self.source.Ways(mesh), (low, high), laid
        for b in self.held:
            self.ways.blocked(b, BLOCKED_COST)

    def around(self, points, margin):
        """Prepare the route search grid around POINTS.
        Reuse the grid if it covers POINTS with half the requested horizontal margin and the full vertical margin.
        Otherwise build a grid with the full margins."""
        low = [min(p[k] for p in points) - (margin if k < 2 else MARGIN_UP) for k in range(3)]
        high = [max(p[k] for p in points) + (margin if k < 2 else MARGIN_UP) for k in range(3)]
        if self.ways is None or any(self.corners[0][k] > low[k] + 0.5 * (k < 2) * margin or
                                    self.corners[1][k] < high[k] - 0.5 * (k < 2) * margin for k in range(3)):
            self.part(low, high)

    def goals(self, req, up):
        """Return (candidate floor cells, target point or box center).
        For a box, prefer cells that put the unit's center at least INSIDE from all four sides
        along the box's local x and y axes. The center must also lie inside the box vertically."""
        w, box = self.ways, req.get("box")
        if not box:
            place = w.place([req["to"][0], req["to"][1], req["to"][2] - up + GOAL_FLOOR_OFFSET])
            return ([place] if place else []), req["to"]
        where = [box[k] for k in ("position", "forward", "up")]
        centre, cell = volume_centre(*where, box["extents"]), self.source.CELL
        n = int(0.5 * math.hypot(box["extents"][0], box["extents"][1]) / cell) + 2
        cx, cy = int(math.floor(centre[0] / cell)), int(math.floor(centre[1] / cell))
        deep, some = [], []
        for x in range(cx - n, cx + n + 1):
            for y in range(cy - n, cy + n + 1):
                for i, z in enumerate(w.mesh.floors.get((x, y), ())):
                    p = [(x + 0.5) * cell, (y + 0.5) * cell, z + up]
                    inside, local = volume_inside(p, *where, box["extents"])
                    if inside:
                        some.append((x, y, i))
                        if all(INSIDE <= local[k] <= box["extents"][k] - INSIDE for k in (0, 1)):
                            deep.append((x, y, i))
        return deep or some, centre

    def search(self, start, goals, centre, avoid):
        """Searches for the cheapest route from START to any of GOALS and returns ([(place, how)], reached a goal).
        If no goal is reached, the route ends at the visited place with the smallest horizontal distance
        to CENTRE plus twice the height difference."""
        w, goals = self.ways, set(goals)
        point = w.point

        def away(q):
            return math.hypot(q[0] - centre[0], q[1] - centre[1])

        # The search estimates distance to the circle enclosing all goals, so every goal has estimate zero.
        reach = max((away(point(g)) for g in goals), default=0.0)
        came, cost, done = {start: (None, None)}, {start: 0.0}, set()
        heap, best, end = [(0.0, start)], None, None
        while heap and len(done) < PLACES_MOST:
            _, place = heapq.heappop(heap)
            if place in done:
                continue
            done.add(place)
            if place in goals:
                end = place
                break
            q = point(place)
            near = away(q) + 2.0 * abs(q[2] - centre[2])
            if best is None or near < best[0]:
                best = (near, place)
            for other, length, how in w.steps(place):
                if other in done:
                    continue
                q = point(other)
                c = cost[place] + length * (1.0 + EDGE_COST * w.edge(other)) + w.worse.get(other, 0.0) + \
                    (AVOID_COST if any(math.hypot(q[0] - x, q[1] - y) <= r for x, y, r in avoid) else 0.0)
                if c < cost.get(other, 1e9):
                    cost[other], came[other] = c, (place, how)
                    heapq.heappush(heap, (c + max(0.0, away(q) - reach), other))
        place, out = end if end is not None else best[1], []
        while place is not None:
            before, how = came[place]
            out.append((place, how))
            place = before
        return out[::-1], end is not None

    def shortened(self, way):
        """Shortens WAY by combining walking steps into straight legs up to LEG apart horizontally.
        Returns (place, how) pairs after the start without skipping jumps or drops.
        Rejects a shortcut if a sample along it falls in a column that held up the unit."""
        w, out, i, cell = self.ways, [], 0, self.source.CELL
        held = set(p[:2] for p in w.worse)

        def free(p, q):
            # no straight leg over a place that held the unit
            a, b = w.point(p), w.point(q)
            n = int(flat(a, b) / (0.5 * cell)) + 1
            return not any((int(math.floor((a[0] + (b[0] - a[0]) * k / n) / cell)),
                            int(math.floor((a[1] + (b[1] - a[1]) * k / n) / cell))) in held for k in range(1, n))
        while i < len(way) - 1:
            j = i + 1
            while j + 1 < len(way) and way[j][1] == way[j + 1][1] == "walk" and \
                    flat(w.point(way[i][0]), w.point(way[j + 1][0])) <= LEG and \
                    w.straight(way[i][0], way[j + 1][0]) and (not held or free(way[i][0], way[j + 1][0])):
                j += 1
            out.append(way[j])
            i = j
        return out

    def answer(self, req):
        """The answer to one request (plan.py has the form of both)."""
        if "eye" in req:
            return self.sees(req)
        began = time.time()
        got = {"id": req.get("id"), "way": None, "whole": False, "left": None, "length": None, "why": None}
        got["why"] = self.level()
        if got["why"] is None:
            self.ride(req.get("on"))
        unit_at, box = req["from"], req.get("box")
        aim = req["to"] if not box else volume_centre(*[box[k] for k in ("position", "forward", "up", "extents")])
        for margin in (req.get("margins") or MARGINS) if got["why"] is None else ():
            self.around([unit_at, aim], margin)
            self.plan(req, got, unit_at)
            if got["whole"]:
                break
        if got["way"] is not None and not got["whole"] and req.get("via"):
            self.by_way(req, got, unit_at)
        got["seconds"], got["surfaces"] = round(time.time() - began, 2), self.laid
        return got

    def by_way(self, req, got, unit_at):
        """Looks for a way from UNIT_AT to the saved route, joining it as far along as possible.
        On success, replaces the partial route in GOT with the route to the join and stores the join's
        zero-based index in GOT["via"]."""
        w, up = self.ways, self.up
        start = w.place(unit_at)
        for k in range(len(req["via"]) - 1, -1, -1):
            goals, centre = self.goals({"to": req["via"][k]}, up)
            if not goals or abs(w.point(goals[0])[2] + up - req["via"][k][2]) > VIA_HIGH:
                continue
            way, whole = self.search(start, goals, centre, req.get("avoid") or [])
            if whole:
                got.update(via=k, whole=True, why=None, left=0.0)
                self.store_route(got, way, up)
                return

    def store_route(self, got, way, up):
        """Store the full route's horizontal length in GOT, then convert the shortened route's floor cells
        to world coordinates at the unit's centre height."""
        w = self.ways
        points = [w.point(p) for p, _ in way]
        got["length"] = round(sum(flat(p, q) for p, q in zip(points, points[1:])), 2)
        got["way"] = [[round(q[0], 3), round(q[1], 3), round(q[2] + up, 3), how]
                      for q, how in ((w.point(p), how) for p, how in self.shortened(way))]

    def plan(self, req, got, unit_at):
        """Search the current grid from UNIT_AT and store the route or the reason for failure in GOT.
        A partial route ends at the best place the search reaches. Places marked as blocked in REQ
        cost extra on this search and later searches over the same structure."""
        w = self.ways
        start = w.place(unit_at)
        up = unit_at[2] - w.height(start) if start else UNIT_UP
        self.up = up = up if UNIT_LEAST <= up <= UNIT_MOST else UNIT_UP
        for b in req.get("blocked") or []:
            b = [b[0], b[1], b[2] - up + BLOCKED_FLOOR_OFFSET]
            if b not in self.held:
                self.held.append(b)
                w.blocked(b, BLOCKED_COST)
        goals, centre = self.goals(req, up)
        if start is None:
            got["why"] = "no floor under the unit"
            return
        if not goals and not req.get("box") and not req.get("near"):
            got["why"] = "no floor at the place"
            return
        way, got["whole"] = self.search(start, goals, centre, req.get("avoid") or [])
        self.store_route(got, way, up)
        got["left"] = round(flat(w.point(way[-1][0]), centre), 2)
        got["why"] = None if got["whole"] else "no way all the way there" if goals else "no floor at the place"
