#!/usr/bin/env python3
"""Plan routes and check lines of sight in the running game for run.py's --plan-ways.

    python3 port/winplay/plan.py SOURCE                             (started by the harness)
    python3 port/winplay/plan.py --check WAYFILE --data FOLDER      (no game: planning/way_check.py)

The planner runs in a separate process so the harness can keep polling the game.
It uses Mesh and Ways from SOURCE (port/online/menu_fight.py) to plan over the loaded collision mesh.
The harness opens the game's memory read-only and passes the file descriptor to the planner.
The host may allow only the game's parent to open it. The planner saves no memory contents to disk.

The first JSON line supplies "file" (the descriptor), "moved" (loaded base minus linked base)
and "symbols" (a map from names to linked addresses). This line gets no reply.
Each subsequent request gets one JSON line in reply.

    {"id", "from" [x, y, z], "to" [x, y, z]}    a place, or
    {"id", "from" [x, y, z], "box" {the volume's position, forward, up, extents}}   inside a trigger volume
    and with either, as wanted:
    "blocked" [[x, y, z], ...]          increase the cost of steps near these places for this and later routes
    "avoid" [[x, y, radius], ...]       increase the cost of steps inside these circles
    "via" [[x, y, z], ...]              on a partial route, try saved points in reverse on the same grid.
                                        The reply gives the zero-based index of a successful join in "via".
    "near" true                         allow a partial route for a point with no floor. Boxes already allow this.
    "margins" [m, ...]                  in place of planning/search.py's MARGINS

The reply repeats "id". "way" is null or a list of [x, y, z, how] points after the start.
Each point gives the unit's center in world coordinates and how to reach it (walk, drop or jump).
"whole" means the route reaches a goal or joins the saved route. The caller supplies the rest after a join.
"left" is the horizontal distance to the target or box center, set to zero on a join.
"length" is the horizontal distance along the route before shortening it.
Both are null when the planner finds no route. An exception reply omits both fields.
"seconds", "surfaces" and "why" give the planning time, number of surfaces laid out and reason for any shortfall.

A third request asks what can be seen from a place:

    {"id", "eye" [x, y, z], "at" [[x, y, z], ...]}

The reply gives "id" and one boolean in "sees" per target, in order. The test trims both ends and uses
nearby surfaces and requested objects. On a level() error, "sees" is null and "why" gives the reason.

If the planner raises an exception on any request, the reply gives "id", "way" set to null,
"whole" set to false and the error in "why". This reply has no "sees" field.
The planner discards its state and continues with the next request.

The level mesh excludes doors and other machines. Any request can add object surfaces with
"on" [object address, definition table address] or a list of such pairs.
The planner uses the object's node positions for both routes and sight lines."""

import json
import os
import resource
import struct
import sys

PORT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if PORT not in sys.path:
    sys.path.append(PORT)

from winplay.memory import read_exact  # noqa: E402
from winplay.paths import load_script  # noqa: E402
from winplay.planning.search import Planner  # noqa: E402
from winplay.planning.way_check import check_file  # noqa: E402

MEMORY_MOST = 6 << 30   # bytes this process may take


class Memory:
    """The run's memory as the Mesh class reads it, over the open file NUMBER."""

    def __init__(self, number, moved, symbols):
        self.file = os.fdopen(number, "rb", buffering=0)
        self.symbols = dict((n, a + moved) for n, a in symbols.items())

    def bytes(self, address, size):
        return read_exact(self.file, address, size)

    def get(self, address, form):
        data = self.bytes(address, struct.calcsize(form))
        return None if data is None else struct.unpack(form, data)

    def word(self, address):
        got = self.get(address, "<I")
        return got[0] if got else 0

    def pointer(self, name):
        return self.word(self.symbols[name])


def answer_all(source):
    """The harness's requests answered, line by line, until it closes the pipe."""
    resource.setrlimit(resource.RLIMIT_AS, (MEMORY_MOST, MEMORY_MOST))
    first = json.loads(sys.stdin.readline())
    planner = Planner(load_script("winplay_plan_source", source), Memory(first["file"], first["moved"], first["symbols"]))
    for line in sys.stdin:
        if not line.strip():
            continue
        req = json.loads(line)
        try:
            got = planner.answer(req)
        except Exception as e:                  # (a level half loaded, or gone: this plan alone fails)
            got = {"id": req.get("id"), "way": None, "whole": False, "why": "%s: %s" % (type(e).__name__, e)}
            planner.forget()
        sys.stdout.write(json.dumps(got) + "\n")
        sys.stdout.flush()


def main():
    if len(sys.argv) == 5 and sys.argv[1] == "--check" and sys.argv[3] == "--data":
        print("\n".join(check_file(sys.argv[2], sys.argv[4])))
    elif len(sys.argv) == 2 and os.path.isfile(sys.argv[1]):
        answer_all(sys.argv[1])
    else:
        sys.exit("plan.py: one argument, the file with the Mesh and Ways classes")


if __name__ == "__main__":
    main()
