"""Check how ways.py finds routes and lists objects on a made-up map."""
import contextlib
import io
import math
import os
import re

import test_discs
import ways
from planner.floors import Frame
from tests.common import check, scratch
from tests.worlds import MadeUpMap


def write_made_up_map(name):
    """Write the test map and return its data folder, file path and original contents."""
    folder = os.path.join(scratch(), name)
    maps = os.path.join(folder, "maps")
    os.makedirs(maps)
    path = os.path.join(maps, "made-up")
    data = MadeUpMap().data
    with open(path, "wb") as f:
        f.write(data)
    return folder, path, data


def run_ways(copy, *words):
    """Run ways.py on the made-up map in this copy of the game, with these extra arguments. Return its exit code and printed
    output."""
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        code = ways.main(["--data", copy, "--volumes", "3", "--frame=10,20,5,90", "--region=-1,14,-4,4,-2,4", *words])
    return code, out.getvalue()


@check
def ways_over_made_up_map():
    """Check a way from ways.py on a made-up map. Only the machine's tilted arm bridges the gap between the floors, and the
    way must go round a wall to reach it."""
    folder, _, _ = write_made_up_map("ways-data")
    code, text = run_ways(folder, "--", "0.5,-1.5,0", "11.5,0,1")
    assert code == 1 and "no way" in text and "the machines' 0 kept" in text, text
    code, text = run_ways(folder, "--machines", "0", "--", "0.5,-1.5,0", "11.5,0,1")
    assert code == 0 and "the machines' 1 kept" in text, text
    way = [tuple(float(x) for x in q.split(",")) for q in re.findall(r"\(([^()]*)\)", text.split(": ")[-1])]
    assert math.dist(way[0], (0.5, -1.5, 0.0)) < 0.3 and math.dist(way[-1], (11.5, 0.0, 1.0)) < 0.3, way
    # The wall ends at y = 1. Interpolate the route's height at x = 6, where the arm is 0.5 high.
    assert max(q[1] for q in way if q[0] < 4.0) > 1.0, way
    over = [a[2] + (6.0 - a[0]) / (b[0] - a[0]) * (b[2] - a[2]) for a, b in zip(way, way[1:]) if a[0] <= 6.0 < b[0]]
    assert len(over) == 1 and 0.2 < over[0] < 0.8, (over, way)


@check
def lists_of_made_up_map():
    """Check what ways.py lists of a made-up map: boxes, machines and weapons, by numbers and never by a name. A file that
    is no map is passed over, and the map file stays unchanged."""
    folder, path, data = write_made_up_map("ways-lists")
    with open(os.path.join(folder, "maps", "a-short-one"), "wb") as f:
        f.write(b"no map")
    # Volume 2 uses its machine's coordinates. Volume 1 uses the start's frame.
    code, text = run_ways(folder, "--boxes", "2")
    assert "in the frame of script object 7" in text and "volume 2: (%.2f, %.2f, %.2f)" % Frame(
        (10.0, 20.0, 5.0), math.radians(90.0)).world((2.0, 0.0, 0.0)) in text, text
    code, text = run_ways(folder, "--list", "--boxes", "1")
    assert "hangs" not in text, text
    assert code == 0 and \
            "machine 0: type 0, script object 7, at (6.00, 0.00, 0.00), 5.0 across, not by itself" in text, text
    assert "volume 1: (1.00, 0.00, 0.00)" in text and "1.00 high" in text, text
    code, text = run_ways(folder, "--boxes", "2,1", "--machines", "0,0", "--", "0.5,-1.5,0", "11.5,0,1")
    assert code == 0 and text.index("volume 2:") < text.index("volume 1:") and "the machines' 2 kept" in text, text
    for option in ("--boxes", "--machines"):
        errors = io.StringIO()
        with contextlib.redirect_stderr(errors):
            try:
                run_ways(folder, option, "0,,1")
            except SystemExit as e:
                assert e.code == 2 and option in errors.getvalue(), errors.getvalue()
            else:
                raise AssertionError(option + " accepted an empty number")
    # the weapons the level keeps, those in the region only
    code, text = run_ways(folder, "--weapons")
    assert code == 0 and text == "weapon 0: type 1, script object -1, at (3.00, -1.00, 0.20)\n", text
    assert "name" not in text
    with open(path, "rb") as f:
        assert f.read() == data


@check
def ways_over_a_map_in_a_disc_image():
    """ways.py prints the same route and lists for a map in a disc image as for the same map in a folder, and
    leaves the image as it is. In the image another file begins behind the map, and nothing of it is read as the map's."""
    folder, _, data = write_made_up_map("ways-image")
    image = os.path.join(scratch(), "ways.iso")
    test_discs.make_image(image, {"maps/a-short-one": b"no map", "maps/made-up": data, "maps/next": b"\xff" * 5000})
    with open(image, "rb") as f:
        before = f.read()
    told = [run_ways(copy, "--list", "--weapons", "--machines", "0", "--", "0.5,-1.5,0", "11.5,0,1") for copy in (folder, image)]
    assert told[0] == told[1] and told[0][0] == 0 and "weapon 0" in told[0][1], told
    with open(image, "rb") as f:
        assert f.read() == before
