#!/usr/bin/env python3
"""port/play/ways.py: a tool to run by hand that prints routes over a level's floors from place to place. It plans them
from the player's own map file, before any run has been there.

--volumes picks the level by its number of trigger volumes: 52 is the third level. --structure picks one part of the
level's collision mesh. The exit code is 1 if a route falls short of its goal.

The output identifies objects by number and prints no names from the map.
The third level uses the player's start, x forward, y left and z up. The fourth and fifth share an origin and use
world axes. For the sixth and seventh give --frame.
From the eighth level on, the driver plans routes in world coordinates.

    python3 port/play/ways.py --data COPY --volumes 52 --structure 3 --region=-72,2,-100,-25,-32,-2 \\
        --machines 0 -- -7.7,-67.1,-13.0 -41.0,-53.8,-12.0
    python3 port/play/ways.py --data COPY --volumes 107 -- -441.8,31.1,15.7 5
    ... --list          the machines in the region: their number, type, script object number, place and size, and
                        which do not open by themselves
    ... --weapons       the weapons the level keeps in the region: their number, type, script object number and place
    ... --boxes 21,26   those trigger volumes' corners and heights

COPY is the image of the disc, or the folder that holds maps/.
A place is x,y,z or a trigger volume number. A number normally means the centre of the volume.
From the eighth level on, a numbered destination means a place to stand clear of the volume's sides and top.
On earlier levels --machines adds floors missing from the structure's mesh, such as the third level's gun arm across a gap."""
import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(HERE)
sys.dont_write_bytecode = True      # (no compiled copies left in the folders it reads from)
from driver.geometry import box, centre  # noqa: E402
from driver.levels import level3, level4, level5  # noqa: E402
from driver.levels.later import LEVELS  # noqa: E402
from planner import GRIDS  # noqa: E402
from planner.floors import Floors, Frame, Region, movement  # noqa: E402
from planner.map_file import level_file  # noqa: E402
from planner.search import Grid, Search, off_point  # noqa: E402

GOAL_HORIZONTAL_TOLERANCE = 0.1
MACHINE_RADIUS_OFFSET = 4  # cull_radius in the object definition (include/objects/object_tag_definitions.h)
MACHINE_NOT_AUTOMATIC = 1  # k_machine_not_automatic_flag (include/objects/machine_object_type.h)


def numbers(text, count):
    got = tuple(float(x) for x in text.split(","))
    if len(got) != count:
        raise argparse.ArgumentTypeError("%d numbers wanted: %s" % (count, text))
    return got


def place(text):
    """A place's three numbers, or a trigger volume's one."""
    return numbers(text, 3) if "," in text else int(text)


def shown(point):
    return "(%.2f, %.2f, %.2f)" % tuple(point)


def frame_of(volumes, reads, asked):
    """The requested frame, the world's for later levels, the fourth level's for the fourth and fifth, or the third
    level's from its boxes. None if those boxes are unread."""
    if asked:
        *place, facing = asked
        return Frame(tuple(place), math.radians(facing))
    if volumes in LEVELS:
        return Frame((0.0, 0.0, 0.0), 0.0)
    start = (level4.START, 0.0) if volumes in (level4.VOLUMES, level5.VOLUMES) else level3.start_frame(reads)
    return Frame(*start) if start else None


# ---- what is in the level


def tell_boxes(memory, reads, frame, asked):
    """Print each box's four base corners and height. A box attached to an object stays in that object's frame."""
    for n in asked:
        b = box(reads, n)
        if b is None:
            print("volume %d: not a box" % n)
            continue
        on = memory.carrier(n)
        ends = [[b.corner[k] + b.forward[k] * b.extent[0] * i + b.left[k] * b.extent[1] * j for k in range(3)]
                for i, j in ((0, 0), (1, 0), (1, 1), (0, 1))]
        print("volume %d: %s, %.2f high%s" % (n, " ".join(shown(q if on >= 0 else frame.into(q))
                                                          for q in ends), b.extent[2],
                                              ", in the frame of script object %d, on which it hangs" % on
                                              if on >= 0 else ""))


def tell_machines(memory, frame, there):
    for i, (kind, script_id, at, _, flags) in enumerate(memory.machines()):
        if there(at):
            radius_reading = memory.get(memory.type_tag(kind) + MACHINE_RADIUS_OFFSET, "<f")
            radius = radius_reading[0] if radius_reading else 0.0
            opening = ", not by itself" if flags & MACHINE_NOT_AUTOMATIC else ""
            print("machine %d: type %d, script object %d, at %s, %.1f across%s" % (
                i, kind, script_id, shown(frame.into(at)), 2.0 * radius, opening))


def tell_weapons(memory, frame, there):
    for i, (kind, script_id, at) in enumerate(memory.weapons()):
        if there(at):
            print("weapon %d: type %d, script object %d, at %s" % (i, kind, script_id, shown(frame.into(at))))


# ---- the ways


def tell_way(start, goal, end, way):
    print("%s to %s: %s" % (start, goal, end + ", ".join(shown(p[:3]) + ("" if p[3] == "walk" else " " + p[3])
                                                         for p in way)))


def later_ways(a, places):
    """Ask the driver's planner for a route between each consecutive pair of places.
    Use its saved grids and movement rules, ignoring --region, --machines, --jump and --drop.
    Print the routes and return the number that fall short."""
    floors, bad = Floors(a.data, a.volumes, GRIDS), 0
    for start, goal in zip(places, places[1:]):
        at = list(centre(floors.boxes[start])) if isinstance(start, int) else start
        got = floors.answer(dict({"volume": goal} if isinstance(goal, int) else {"point": goal}, at=at,
                                 structure=a.structure))
        bad += got["end"] != "there"
        tell_way(start, goal, got["end"] + ", ", got["way"])
    return bad


def ways(a, memory, reads, frame, places):
    """Find routes between consecutive places on the selected floors and machines.
    Print the routes and return the number of pairs with no complete route."""
    memory.structure(a.structure)
    movement(a.jump, a.drop)
    more = [surface for i in a.machines for surface in memory.shape(i)]
    mesh, bad = Region(memory, frame, a.region, more), 0
    print("%d of the structure's %d surfaces and the machines' %d kept, %d places to stand at" % (
        mesh.kept, mesh.surfaces, len(more), sum(len(v) for v in mesh.floors.values())))
    search = Search(Grid(mesh))
    points = [tuple(centre(box(reads, p))) if isinstance(p, int) else frame.world(p) for p in places]
    for i, (start, goal) in enumerate(zip(points, points[1:])):
        at, to = search.grid.place(start), search.grid.place(goal)
        whole = False
        if at and to:
            reached = off_point(search.grid.point(to), GOAL_HORIZONTAL_TOLERANCE)
            found, whole, _ = search.way(at, reached)
        bad += not whole
        tell_way(places[i], places[i + 1], "" if whole else "no way",
                 [frame.into(p) + (how,) for p, how in search.smooth(found)] if whole else ())
    return bad


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"),
                    help="the disc image, or the folder that holds maps/ (default: $HALO2_PORT_DRIVE_D)")
    ap.add_argument("--volumes", type=int, default=level3.VOLUMES, help="the level: how many trigger volumes it has")
    ap.add_argument("--structure", type=int, default=0)
    ap.add_argument("--region", type=lambda t: numbers(t, 6), default=(-1e6, 1e6) * 3,
                    help="x0,x1,y0,y1,z0,z1 in the start's frame")
    # argparse uses the converter's name in errors. Keep "<lambda>" for both options.
    integer_list = lambda text: [int(x) for x in text.split(",")]
    ap.add_argument("--machines", type=integer_list, default=[],
                    help="the placed machines whose shapes to add, by number")
    ap.add_argument("--frame", type=lambda t: numbers(t, 4), help="the start in the world, x,y,z,degrees, where it is "
                    "not known")
    ap.add_argument("--jump", type=float, default=1.2, help="how high a jump reaches (1.08; 1.3 crouched)")
    ap.add_argument("--drop", type=float, default=4.0, help="how far down a way may go over an edge")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--weapons", action="store_true")
    ap.add_argument("--boxes", type=integer_list, default=[])
    ap.add_argument("places", nargs="*", type=place)
    a = ap.parse_args(argv)
    if not a.data:
        ap.error("--data, or HALO2_PORT_DRIVE_D")
    memory, reads = level_file(a.data, a.volumes)
    frame = frame_of(a.volumes, reads, a.frame)
    if frame is None:
        ap.error("--frame is needed for this level")

    def there(point):
        return all(a.region[2 * k] <= v <= a.region[2 * k + 1] for k, v in enumerate(frame.into(point)))
    tell_boxes(memory, reads, frame, a.boxes)
    if a.list:
        tell_machines(memory, frame, there)
    if a.weapons:
        tell_weapons(memory, frame, there)
    if len(a.places) < 2:
        return 0
    try:
        bad = later_ways(a, a.places) if a.volumes in LEVELS else ways(a, memory, reads, frame, a.places)
    except ValueError as e:
        ap.error(str(e))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
