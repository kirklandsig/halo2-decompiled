"""Build and save floor grids from a level's map file and search them for routes.
A structure is a part of the level that the game loads together. Each has a grid of its own.
Start with Floors.answer for the driver's requests. Floors.grid loads a structure's grid or calls
Floors.lay to build it from collision surfaces."""
import fcntl
import math
import os
import pickle

import menu_fight
from driver.geometry import Box, box, center
from driver.levels.later import LEVELS
from planner.map_file import level_file
from planner.search import Grid, Search, off_box, off_point

# STEP is the greatest rise a unit can walk up. A 45-degree slope rises 0.28 across a diagonal.
# When checking room for the body, ignore solid layers below CLEAR above the floor.
# They may belong to the next column of the slope.
STEP, CLEAR = 0.36, 0.52
JUMP = 0.95             # so high a ledge a crouched jump comes onto
DROP = 8.0              # so far down a way may go over an edge
MARGIN, UNDER, OVER = 25.0, 60.0, 60.0      # what a grid takes in round the level's volumes
DOOR_MIN_HEIGHT = 1.0
DOOR_WIDTH_THRESHOLD = 0.6     # a door is thinner than this on one axis and wider on the other
START_RADIUS = 6               # columns to search on each side of the starting point
FIRST_GOAL_CLOSE = 4.0         # below this distance short of the first goal, skip alternatives


def movement(jump, drop):
    """Set how a unit moves for all of menu_fight's steps from column to column."""
    menu_fight.STEP, menu_fight.JUMP, menu_fight.DROP = STEP, jump, drop


class Frame:
    """The start's frame: its place in the world and its facing."""

    def __init__(self, origin, facing):
        self.origin, self.cos, self.sin = origin, math.cos(facing), math.sin(facing)

    def into(self, p):
        x, y = p[0] - self.origin[0], p[1] - self.origin[1]
        return x * self.cos + y * self.sin, y * self.cos - x * self.sin, p[2] - self.origin[2]

    def world(self, q):
        return (self.origin[0] + q[0] * self.cos - q[1] * self.sin, self.origin[1] + q[0] * self.sin + q[1] * self.cos,
                self.origin[2] + q[2])


class Region(menu_fight.Mesh):
    """Build floors from the structure's surfaces and any extra surfaces inside the selected bounds.
    The bounds are (x0, x1, y0, y1, z0, z1) in the given frame. A function can choose them from the
    bounds of the structure's own surfaces. menu_fight.Mesh reads the surfaces and calls share to lay them out.
    It then calls body to drop each floor that has no room to stand. share tests each surface's bounding box
    before it clips the surface to the region's four sides."""

    def __init__(self, memory, frame, region, more=()):
        self.frame, self.region, self.more = frame, region, list(more)
        menu_fight.Mesh.__init__(self, memory)

    @staticmethod
    def placed(surface_groups):
        """Yield each surface's corners and normal in world coordinates.
        Each group pairs surfaces with a placement matrix or None for surfaces already in place."""
        for surfaces, matrix in surface_groups:
            if matrix is None:
                yield from surfaces
                continue
            scale, position = matrix[0], matrix[10:13]
            forward, left, up_axis = matrix[1:4], matrix[4:7], matrix[7:10]
            for corners, normal in surfaces:
                world_corners = [[position[k] + scale * (forward[k] * c[0] + left[k] * c[1] + up_axis[k] * c[2])
                                  for k in range(3)] for c in corners]
                world_normal = [forward[k] * normal[0] + left[k] * normal[1] + up_axis[k] * normal[2] for k in range(3)]
                yield world_corners, world_normal

    def share(self, surface_groups):
        """Clip the surfaces that touch the region to its four sides and pass them to menu_fight.
        Raise deep surfaces by whole layers so the mesh reader can keep their heights apart.
        Then restore the original floor heights and layer origin."""
        if callable(self.region):
            ends = list(zip(*(self.frame.into(c) for corners, _ in self.placed(surface_groups) for c in corners)))
            self.region = self.region(tuple(f(e) for e in ends for f in (min, max)) or None)
        keep = [(self.cropped(corners), up) for corners, up in self.placed(surface_groups + [(self.more, None)])
                if self.touches(corners)]
        keep = [(corners, up) for corners, up in keep if len(corners) > 2]
        self.kept, lift = len(keep), 0.0
        if keep:
            # The mesh reader puts everything below its lowest layer into that layer.
            # Raise deep surfaces by whole layers, then restore the floor heights and layer origin.
            *_, z0, _ = self.region
            _, _, under = self.frame.world((0.0, 0.0, z0))
            lowest = max(min(z for corners, _ in keep for _, _, z in corners), under)
            lift = max(0.0, menu_fight.LAYER * math.ceil((self.low + 1.0 - lowest) / menu_fight.LAYER))
        raised_surfaces = [([(c[0], c[1], c[2] + lift) for c in corners], normal) for corners, normal in keep]
        menu_fight.Mesh.share(self, [(raised_surfaces, None)])
        self.floors = dict((key, [h - lift for h in heights]) for key, heights in self.floors.items())
        self.low -= lift

    def touches(self, corners):
        """Return True if the surface's bounding box extends inside the region on all three axes.
        Contact only at a boundary does not count."""
        at = list(zip(*(self.frame.into(c) for c in corners)))
        return all(min(at[k]) < self.region[2 * k + 1] and max(at[k]) > self.region[2 * k] for k in range(3))

    def cropped(self, corners):
        """A surface's part inside the region's four sides (some are hundreds of units long)."""
        for k in (0, 1):
            for limit, sign in ((self.region[2 * k], -1.0), (self.region[2 * k + 1], 1.0)):
                # Positive distances lie outside this side. Insert a corner wherever an edge crosses it.
                over = [sign * (self.frame.into(c)[k] - limit) for c in corners]
                out = []
                for i, (c, o) in enumerate(zip(corners, over)):
                    b, was = corners[i - 1], over[i - 1]
                    if (was > 0.0) != (o > 0.0):
                        t = was / (was - o)
                        out.append([b[j] + t * (c[j] - b[j]) for j in range(3)])
                    if o <= 0.0:
                        out.append(c)
                corners = out
                if len(corners) < 3:
                    return []
        return corners

    def body(self, x, y, z):
        """Return True if a player at height z in column x, y touches something solid in it or in the four
        columns beside it. Solid layers less than CLEAR above the floor do not count, as they may belong to
        the next column of the slope."""
        bits, solid = self.layers(z + CLEAR, z + menu_fight.HEAD), self.solid
        return bool((solid.get((x, y), 0) | solid.get((x + 1, y), 0) | solid.get((x - 1, y), 0) |
                     solid.get((x, y + 1), 0) | solid.get((x, y - 1), 0)) & bits)


class Floors:
    """One level's floors, and the answers to the driver's questions."""

    def __init__(self, folder, volumes, kept=None):
        self.volumes, self.kept, self.grids = volumes, kept, []
        movement(self.level.get("jump", JUMP), DROP)
        self.memory, reads = level_file(folder, volumes)
        self.boxes = dict((i, box(reads, i)) for i in range(volumes))
        self.doors = self.shut_doors()

    @property
    def level(self):
        """What driver/levels/later.py has of the level."""
        return LEVELS.get(self.volumes, {})

    def shut_doors(self):
        """The doors the planner takes to stay shut, as (box, a bit for each structure it stands
        in): walls to the player."""
        got = []
        for i, (_, _, place, yaw, _) in enumerate(self.memory.machines()):
            if i in self.level.get("open", ()) or not self.memory.looks_shut(i):
                continue                    # "open" lists doors that actors can pass through
            corners = [p for surface, _ in self.memory.shape(i) for p in surface]
            if not corners:
                continue
            c, s = math.cos(yaw), math.sin(yaw)
            axes = ((c, s, 0.0), (-s, c, 0.0), (0.0, 0.0, 1.0))
            own = [[sum(axis[k] * (p[k] - place[k]) for k in range(3)) for p in corners] for axis in axes]
            low, size = [min(q) for q in own], [max(q) - min(q) for q in own]
            if size[2] > DOOR_MIN_HEIGHT and min(size[:2]) < DOOR_WIDTH_THRESHOLD < max(size[:2]):
                corner = tuple(place[k] + sum(low[j] * axes[j][k] for j in range(3)) for k in range(3))
                got.append((Box(*axes, corner, tuple(size)), self.memory.stands_in(self.memory.machine_at(i))))
        return got

    # ---- a structure's floors

    def region(self, st, extent=None):
        """Bound the grid around trigger volumes unattached to objects. Use the level's "near" list if given.
        Otherwise start with all such volumes. If at least three have centers inside the structure's
        extent, use their bounds when that gives a smaller grid."""
        free = [i for i, b in self.boxes.items() if b and self.memory.carrier(i) < 0]
        own = self.level.get("near", {}).get(st)
        whole = self.box_round(free if own is None else [i for i in free if i in own])
        if own is None and extent:
            there = [i for i in free if all(extent[2 * k] <= v <= extent[2 * k + 1]
                                            for k, v in enumerate(center(self.boxes[i])))]
            if len(there) > 2:
                return min(whole, self.box_round(there), key=self.content)
        return whole

    @staticmethod
    def content(bounds):
        """How much space a grid's bounds hold."""
        x0, x1, y0, y1, z0, z1 = bounds
        return (x1 - x0) * (y1 - y0) * (z1 - z0)

    def box_round(self, volumes):
        """Bound the volumes' corners on each axis. Trim one in every 200 values from each end
        to exclude distant outliers, then add the margins."""
        at = [[], [], []]
        for b in (self.boxes[i] for i in volumes):
            for n in range(8):
                for k in range(3):
                    at[k].append(b.corner[k] + sum(b[j][k] * b.extent[j] * (n >> j & 1) for j in range(3)))
        (x0, x1), (y0, y1), (z0, z1) = ((q[len(q) // 200], q[-1 - len(q) // 200]) for q in map(sorted, at))
        return x0 - MARGIN, x1 + MARGIN, y0 - MARGIN, y1 + MARGIN, z0 - UNDER, z1 + OVER

    def lay(self, st):
        """A structure's floors, laid out from the map file: {"floors", "solid", "low"}."""
        memory, more = self.memory, []
        memory.structure(st)
        # (the level's machines that are floors where placed or at a given offset)
        for also in self.level.get("machines", {}).get(st, ()):
            number, off = also if isinstance(also, tuple) else (also, (0.0, 0.0, 0.0))
            for i, (_, script_id, *_) in enumerate(memory.machines()):
                if script_id != number:
                    continue
                more += [([[p[k] + off[k] for k in range(3)] for p in corners], up) for corners, up in memory.shape(i)]
        laid = Region(memory, Frame((0.0, 0.0, 0.0), 0.0), lambda extent: self.region(st, extent), more)
        # Drop solid-layer bits more than about five units below the region to keep the integers small.
        *_, z0, _ = laid.region
        cut = max(0, int((z0 - 5.0 - laid.low) / menu_fight.LAYER))
        return {"floors": laid.floors, "solid": dict((k, v >> cut) for k, v in laid.solid.items() if v >> cut),
                "low": laid.low + cut * menu_fight.LAYER}

    def keep(self, st):
        """The file with a structure's floors, laid out if it is not there yet. Two processes may want the same one (the
        planner, and the one that lays floors out ahead of it): the second waits for the first one's."""
        os.makedirs(self.kept, exist_ok=True)
        path = os.path.join(self.kept, "%d.%d.pickle" % (self.volumes, st))
        with open(path + ".lock", "w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            if not os.path.exists(path):
                laid, part = self.lay(st), "%s.%d" % (path, os.getpid())
                with open(part, "wb") as f:
                    pickle.dump(laid, f, 4)
                os.replace(part, path)
        return path

    def grid(self, st):
        """Return a structure's grid. Keep the two most recently loaded grids in memory."""
        for known, grid in self.grids:
            if known == st:
                return grid
        if self.kept:
            with open(self.keep(st), "rb") as f:
                got = pickle.load(f)
        else:
            got = self.lay(st)
        mesh = menu_fight.Mesh()
        mesh.floors, mesh.solid, mesh.low = got["floors"], got["solid"], got["low"]
        self.grids = [(st, Grid(mesh))] + self.grids[:1]
        return self.grids[0][1]

    # ---- the questions

    def answer(self, q):
        """Answer a request for nearby machines, a grid of the ground, or a route from "at" to a volume or point.
        A route gives "way" as [x, y, z, how] steps and "to" as the target volume number or None for a point.
        The "end" is "there" if the route reaches the goal, "switch" if it reaches a switch volume,
        or "near" if it stops short. If there is no floor near the start, the route is empty,
        ends with "no floor" and has no "to" field.
        The keys of a request: "machines" is a point, and "reach" the farthest distance from it.
        "ground" is a point. A request for the ground or a route needs "structure", the structure's number.
        A route leads to "volume", a trigger volume's number, or to "point", within "near" of it horizontally
        and one unit vertically.
        "switches" lists other volumes to try. "held" lists points that cost extra to pass.
        "kill" lists volumes that the search avoids. Shortcuts in the returned route may cross them.
        "no_jumps", "most_drop" and "most_cost" limit the search (Search)."""
        if "machines" in q:
            return {"machines": self.machines(q["machines"], q.get("reach", 4.0))}
        grid = self.grid(q["structure"])
        if "ground" in q:
            return {"ground": grid.ground(q["ground"])}
        start = grid.place(q["at"], START_RADIUS)
        if start is None:
            return {"way": [], "end": "no floor"}
        search = self.search(grid, q)
        goal, switches = [(q.get("volume"), "there")], [(v, "switch") for v in q.get("switches", ())]
        if switches and "volume" in q and not grid.floor_near(self.boxes[q["volume"]]):
            # (the goal may lie in another structure, and the search for it could go over every floor of
            # this one: the switches first)
            got = self.first_way(search, start, switches, q)
            if got["end"] == "switch":
                return got
            switches = []
        return self.first_way(search, start, goal + switches, q)

    def search(self, grid, q):
        """The search for a question: what is shut, what held the unit, and the columns that carry upwards."""
        st = q["structure"]
        search = Search(grid, [b for b, where in self.doors if where >> st & 1],
                        [self.boxes[n] for n in q.get("kill", ()) if self.boxes.get(n)], bool(q.get("no_jumps")),
                        q.get("most_drop", math.inf), q.get("most_cost", math.inf))
        for point in q.get("held", ()):
            search.held_at(point)
        for foot, top in self.level.get("carried", {}).get(st, ()):
            search.add_lift(foot, top)
        return search

    def first_way(self, search, start, goals, q):
        """Returns the first complete route found in goal order, or the partial route to the first goal.
        Skips the other goals if the first route falls just short. Returns None for no goals."""
        near = None
        for volume, end in goals:
            found, whole, short = search.way(start, off_point(q["point"], q.get("near", 0.5)) if volume is None
                                             else off_box(self.boxes[volume]))
            if whole or near is None:
                got = {"way": [[round(v, 2) for v in point] + [how] for point, how in search.smooth(found)], "end": end
                       if whole else "near", "to": volume}
                if whole:
                    return got
                near = got
                if short < FIRST_GOAL_CLOSE:
                    break                   # (a lift or a car may stand there: try no other structure)
        return near

    def machines(self, at, reach):
        """The four machines placed nearest to a point, within reach: (how far, number, script object, place)."""
        got = ((math.dist(place, at), i, name, place) for i, (_, name, place, _,
                                                              _) in enumerate(self.memory.machines()))
        return sorted((round(d, 2), i, name, [round(x, 2) for x in place]) for d, i, name, place in got
                      if d <= reach)[:4]
