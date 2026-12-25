#!/usr/bin/env python3
"""port/winplay/plan.py: plans ways through a going run's level, for run.py's --plan-ways.

    python3 port/winplay/plan.py SOURCE                             (started by the harness)
    python3 port/winplay/plan.py --check WAYFILE --data FOLDER      (no game: planning/way_check.py)

A process of its own beside the harness, so that a plan never holds the run's loop up. It reads the loaded structure's
collision mesh from the run's memory with the Mesh and Ways classes of SOURCE (port/online's menu_fight.py; they take only a
process's memory and the image's symbols), and answers one line of JSON for each line it is given. The memory is a file the
harness has opened for reading and hands down: the host may let only a process's parent open it, and the harness is the
run's. Nothing is written to it, and nothing read from it is kept in a file.

The first line in: {"file" (the memory's open file number), "moved" (the image's base less the one it was linked for),
"symbols" {name: address}}. Then requests:

    {"id", "from" [x, y, z], "to" [x, y, z]}    a place, or
    {"id", "from" [x, y, z], "box" {the volume's position, forward, up, extents}}   inside a trigger volume
    and with either, as wanted:
    "blocked" [[x, y, z], ...]          places the player was held at
    "avoid" [[x, y, radius], ...]       places to keep off
    "via" [[x, y, z], ...]              a way known to lead there: when none is found all the way, one to the furthest of its
                                        places that can be come to is (its number from 0 is "via" in the answer)
    "near" true                         the place may have no floor (an enemy in the air): the way to the place nearest to it
    "margins" [m, ...]                  in place of planning/search.py's MARGINS

The answer: {"id", "way" [[x, y, z, how], ...] or null, "whole": whether the way gets there (else it ends at the place
nearest to it that can be reached), "left": how far from there it ends, "length", "seconds", "surfaces": how many were laid
out, "why"}. HOW is walk, drop or jump: how the leg to that place is made. Every point is the centre of the player's unit, in
the world.

A third request asks what can be seen from a place:

    {"id", "eye" [x, y, z], "at" [[x, y, z], ...]}

Its answer is {"id", "sees" [true or false, ...]}: whether the straight line to each passes no surface of the mesh. A door or
a machine is no part of it.

Every request may have "on" [an object's address, the address of the level's table of definitions], or a list of such pairs:
that object's own collision surfaces count too, each where the object's nodes have it at that moment, for a sight line and
for a way over it."""

import json
import os
import resource
import struct
import sys

PORT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if PORT not in sys.path:
    sys.path.append(PORT)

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
        try:
            self.file.seek(address)
            data = self.file.read(size)
        except (OSError, ValueError, OverflowError):
            return None
        return data if len(data) == size else None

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
