"""Find a route across a grid when the known route and a straight walk fail.

In s["search"], "anchor" is the grid origin. "visited" and "fails" record visits and penalties by (cell, floor).
"tries" counts short steps by (start, destination, floor). "shut" holds blocked edges on each floor.
"avoid" excludes cells unless they are goals."""
import heapq
import math

from driver.geometry import center, flat, local
from driver.walk import push_ticks

REACH = 40                  # cells the grid goes each way from its first
SHUT_AFTER = 3              # penalty at which an unvisited cell counts as solid when planning to a goal
EDGES_WITHIN = 15           # cells each way from its first in which the tower levels' edges are looked for


class Search:
    """The driver's search."""

    # ---- the grid

    def cell_of(self, search, p):
        a, c = search["anchor"], self.o["cell"]
        return math.floor((p[0] - a[0]) / c + 0.5), math.floor((p[1] - a[1]) / c + 0.5)

    def cell_mid(self, search, cell):
        a, c = search["anchor"], self.o["cell"]
        return a[0] + cell[0] * c, a[1] + cell[1] * c

    @staticmethod
    def floor_of(search, p):
        """Round the height relative to the grid origin to the nearest whole unit."""
        return math.floor(p[2] - search["anchor"][2] + 0.5)

    def new_search(self, pos):
        """Build a grid centered on pos. Mark the avoid circles, any lethal volumes at the starting height, allowing
        a margin of 0.4 around each volume, and what lies past the edge of a tower level's narrow floor."""
        search = {"anchor": pos, "shut": {}, "fails": {}, "visited": {}, "notgoal": set(), "forgot": 0, "steps": 0,
                  "failed": 0, "tries": {}, "avoid": set()}
        if "origin" in self.s:
            cells = range(-REACH, REACH + 1)
            for ax, ay, radius in self.o["avoid"]:
                w = self.unframe((ax, ay))
                search["avoid"].update((ix, iy) for ix in cells for iy in cells
                                       if flat(self.cell_mid(search, (ix, iy)), w) <= radius)
        for _, b in self.s.get("kill") or ():
            for cell in self.cells_round(search, b):
                at = local(self.cell_mid(search, cell) + (pos[2],), b)
                if all(-0.4 <= at[k] <= b.extent[k] + 0.4 for k in range(3)):
                    search["avoid"].add(cell)
        if self.level in (6, 7):
            near = range(-EDGES_WITHIN, EDGES_WITHIN + 1)
            search["avoid"].update((ix, iy) for ix in near for iy in near
                                   if not self.has_floor(self.cell_mid(search, (ix, iy)) + (pos[2],)))
        return search

    def cells_round(self, search, b):
        """Yield the cells in a square large enough to cover the box's footprint."""
        (cx, cy), r = self.cell_of(search, center(b)), int((b.extent[0] + b.extent[1]) / self.o["cell"]) + 2
        return ((ix, iy) for ix in range(cx - r, cx + r + 1) for iy in range(cy - r, cy + r + 1))

    def goal_cells(self, search, b, z):
        """The cells whose middle is inside the box's footprint (by 0.5, or a quarter of its extent if less)."""
        size, got = b.extent, set()
        mx, my = min(0.5, size[0] / 4), min(0.5, size[1] / 4)
        for cell in self.cells_round(search, b):
            if max(abs(cell[0]), abs(cell[1])) <= REACH:
                at = local(self.cell_mid(search, cell) + (z,), b)
                if mx <= at[0] <= size[0] - mx and my <= at[1] <= size[1] - my:
                    got.add(cell)
        return got

    @staticmethod
    def solid(search, floor, cell):
        return (cell, floor) not in search["visited"] and search["fails"].get((cell, floor), 0) >= SHUT_AFTER

    def plan(self, search, floor, start, goals, explore_to=None):
        """Return the first cell on the cheapest route to a goal, or None if no route exists.
        With explore_to, stop each route at its first unvisited cell. Rank those cells by distance
        to explore_to, route cost and previous failures."""
        shut, reach = search["shut"].setdefault(floor, set()), REACH
        cost, before, heap, best = {start: 0.0}, {}, [(0.0, start)], None
        while heap:
            so_far, cell = heapq.heappop(heap)
            if so_far > cost.get(cell, 1e18):
                continue
            if explore_to is None:
                if cell in goals and cell != start:
                    best = cell
                    break
            elif cell != start and (cell, floor) not in search["visited"]:
                score = flat(self.cell_mid(search, cell),
                             explore_to) / self.o["cell"] + 0.2 * so_far + 1.0 * search["fails"].get((cell, floor), 0)
                if best is None or score < best_score:
                    best, best_score = cell, score
                continue                    # (not planned through a cell never stood in)
            for ax in (-1, 0, 1):
                for ay in (-1, 0, 1):
                    other = (cell[0] + ax, cell[1] + ay)
                    if not ax and not ay or max(abs(other[0]), abs(other[1])) > reach or \
                            frozenset((cell, other)) in shut or \
                            other in search["avoid"] and other not in goals or explore_to is None and \
                            self.solid(search, floor, other):
                        continue
                    c = so_far + (1.41 if ax and ay else 1.0) + 2.0 * search["fails"].get((other, floor), 0)
                    if c < cost.get(other, 1e18):
                        cost[other], before[other] = c, cell
                        heapq.heappush(heap, (c, other))
        if best is None:
            return None
        while before.get(best) != start:
            best = before[best]
        return best

    # ---- a sample of it

    def search_step(self, goal, b, pos, fw, tick, seconds):
        """Takes the next step of the grid search toward the volume's footprint.
        Try a scheduled jump first if the unit is still in the same cell and on the same floor.
        If no route to the footprint is known, the unit explores unvisited cells."""
        s = self.s
        search = s["search"] if "search" in s else self.begin_search(goal, b, pos, tick, seconds)
        floor, here = self.floor_of(search, pos), self.cell_of(search, pos)
        search["visited"].setdefault((here, floor), 0)
        jump_from, jump_to, jump_floor = search.pop("jump_next", None) or (None, None, None)
        if jump_from == here and jump_floor == floor:
            to = self.cell_mid(search, jump_to)
            if self.push(pos, fw, to, push_ticks(flat(pos, to), least=12), tick, "jump", True):
                s["pending"].update({"cell": here, "to": jump_to, "floor": floor, "jump": True})
                return
        goals = set(g for g in self.goal_cells(search, b, pos[2]) if (g, floor) not in search["notgoal"])
        if here in goals and self.over_goal(search, goal, b, goals, here, floor, pos, fw, tick):
            return
        step = self.plan(search, floor, here, goals) if goals else None
        why = "plan"
        if step is None:
            step = self.plan(search, floor, here, set(), explore_to=center(b))
            why = "explore"
        if step is None:
            self.no_way(search, goal, pos, tick, seconds)
            return
        to = self.cell_mid(search, step)
        if not self.face(to, pos, fw, tick) and self.push(pos, fw, to, push_ticks(flat(pos, to)), tick, why):
            s["pending"].update({"cell": here, "to": step, "floor": floor})

    def begin_search(self, goal, b, pos, tick, seconds):
        """A new search, or the one that was left for the known way."""
        s, kept = self.s, self.s.pop("search_kept", None) or {}
        search = s["search"] = kept if kept.get("goal") == goal else self.new_search(pos)
        search["goal"] = goal
        search.pop("from", None)
        self.log("%.1f s t%d: search for volume %s begins at %s, %.2f from its middle%s" % (
            seconds, tick, goal, self.where(pos), flat(pos, center(b)), ", %d cells avoided" % len(search["avoid"])
            if search["avoid"] else ""))
        return search

    def over_goal(self, search, goal, b, goals, here, floor, pos, fw, tick):
        """Tries to nudge the unit into the volume from a goal cell. Returns True for the nudge.
        At the wrong height it rules out all goal cells on this floor. Otherwise it tries once toward
        the center before ruling out the current cell."""
        height = local(pos, b)[2]
        if not 0.0 <= height <= b.extent[2]:
            search["notgoal"].update((g, floor) for g in goals)
            goals.clear()
            self.log("t%d under or over volume %s on floor %d (height %.2f of %.2f): its cells here are no place to "
                     "get to" % (
                tick, goal, floor, height, b.extent[2]))
        elif search.get("nudged") != (here, floor):
            search["nudged"] = (here, floor)
            target = center(b)
            self.push(pos, fw, target, push_ticks(min(flat(pos, target), 1.5)), tick, "nudge")
            return True
        else:
            search["notgoal"].add((here, floor))
            goals.discard(here)
        return False

    def no_way(self, search, goal, pos, tick, seconds):
        """Clear blocked edges, penalties and short-step counts twice, then report the standstill."""
        if search["forgot"] < 2:
            search["forgot"] += 1
            search["shut"], search["fails"], search["tries"] = {}, {}, {}
            self.log("t%d no way left: what was found shut is forgotten (%d)" % (tick, search["forgot"]))
        elif not self.s.get("no_way_said"):
            self.s["no_way_said"] = True
            self.log("%.1f s t%d: no way to volume %s; standing at %s" % (seconds, tick, goal, self.where(pos)))

    def settle_step(self, pend, pos, tick, moved, want):
        """Judges a completed search step and decides whether to retry it or close the edge in both directions.
        A short step that moves far enough within the starting cell leaves the edge open up to a limit.
        From the configured jump goal onward, a blocked step there can get one retry with a jump."""
        search, floor, start, to = self.s["search"], pend["floor"], pend["cell"], pend["to"]
        now, now_floor, key = self.cell_of(search, pos), self.floor_of(search, pos), (start, to, floor)
        search["steps"] += 1
        search["visited"][(now, now_floor)] = search["visited"].get((now, now_floor), 0) + 1
        if now == to:
            search["tries"].pop(key, None)
            verdict = "worked"
        elif now == start and moved >= max(0.1, 0.3 * want) and search["tries"].get(key, 0) < 3:
            search["tries"][key] = search["tries"].get(key, 0) + 1
            verdict = "short (try %d)" % search["tries"][key]
        elif self.o["jump"] and now == start and now_floor == floor and not pend.get("jump") and \
                self.past(self.o["jump"]) and \
                key not in search.setdefault("jumped", set()):
            search["jumped"].add(key)
            search["jump_next"] = key
            verdict = "blocked: again with a jump"
        else:
            search["shut"].setdefault(floor, set()).add(frozenset((start, to)))
            search["fails"][(to, floor)] = search["fails"].get((to, floor), 0) + 1
            search["failed"] += 1
            verdict = "failed (%s)" % ("moved %.2f of %.2f" % (moved, want)
                                       if now == start else "came to cell %d,%d" % now)
        self.log("t%d step %d from cell %d,%d to %d,%d floor %d %s: now %s cell %d,%d floor %d" % (
            (tick, search["steps"]) + start + to + (floor, verdict, self.where(pos)) + now + (now_floor,)))
