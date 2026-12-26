"""The planner's process, begun by client.py: a question a line on its input, an answer a line on its output, until the
input ends. With --lay it lays floors out instead, ahead of the questions."""
import argparse
import json
import os
import sys
import threading
import time

sys.path[0] = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
from planner.floors import Floors  # noqa: E402


def serve(floors):
    """Answer one JSON request per line. Echo its id so the driver can match the reply to the request."""
    for line in sys.stdin:
        q = json.loads(line)
        try:
            got = floors.answer(q)
        except Exception as e:              # (told to the driver's log: a plan that fails must not end the run)
            got = {"way": [], "end": "failed", "why": repr(e)[:300]}
        sys.stdout.write(json.dumps(dict(got, id=q["id"])) + "\n")
        sys.stdout.flush()


def end_with_parent(parent, kept, every=1.0):
    """If the parent exits during --lay, remove this process's unfinished grid file and exit."""
    while os.getppid() == parent:
        time.sleep(every)
    for name in os.listdir(kept) if os.path.isdir(kept) else ():
        if name.endswith(".pickle.%d" % os.getpid()):
            os.remove(os.path.join(kept, name))
    os._exit(1)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--data", required=True, help="the folder that holds maps/")
    ap.add_argument("--volumes", type=int, required=True, help="the level: how many trigger volumes it has")
    ap.add_argument("--grids", help="where the floors are kept (empty: nowhere)")
    ap.add_argument("--lay", metavar="N[,N...]",
                    help="lay these structures' floors out and stop, behind every other process")
    ap.add_argument("--run", type=int, metavar="PID", help="with --lay: the process that began this one, and with whose end "
                    "it ends (by default the parent as this one looks for it, which is late when that one is gone already)")
    a = ap.parse_args()
    if a.lay:
        os.nice(10)
        threading.Thread(target=end_with_parent, args=(a.run or os.getppid(), a.grids), daemon=True).start()
    floors = Floors(a.data, a.volumes, a.grids or None)
    if not a.lay:
        serve(floors)
    try:
        for st in map(int, a.lay.split(",") if a.lay else ()):
            floors.keep(st)
    except ValueError as e:
        raise SystemExit("planner: %s" % e)


if __name__ == "__main__":
    main()
