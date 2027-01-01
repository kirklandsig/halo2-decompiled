"""Send the driver's questions to serve.py in a separate process. The driver can poll for answers as the game runs."""
import json
import os
import subprocess
import sys
import threading

from planner import GRIDS, HERE

AHEAD_FREE = 16         # GiB of available memory needed to lay out floors ahead. The largest structure takes 7 GiB.


def memory_free():
    """Available memory in GiB as the system reports it. Return 0 if unavailable."""
    try:
        with open("/proc/meminfo") as f:
            return next(int(l.split()[1]) for l in f if l.startswith("MemAvailable:")) / 2.0 ** 20
    except (OSError, StopIteration, ValueError, IndexError):
        return 0.0


class Planner:
    """Sends the driver's questions to the planner and collects answers as they arrive.
    ask() returns a question number. got(number) takes the answer once, or returns None while waiting.
    folder names a game folder containing maps/ or a disc image. volumes is the number of trigger volumes
    in the level. It identifies the level's map file. kept is the folder for saved floor grids, or None
    to save none."""

    def __init__(self, folder, volumes, kept=GRIDS):
        self.volumes, self.last, self.answers = volumes, 0, {}
        self.kept, self.requested_ahead, self.laying = kept, set(), None
        self.command = [sys.executable, os.path.join(HERE, "serve.py"), "--data", folder, "--volumes", str(volumes),
                        "--grids", kept or ""]
        self.process = subprocess.Popen(self.command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        threading.Thread(target=self.listen, daemon=True).start()

    def listen(self):
        for line in self.process.stdout:
            got = json.loads(line)
            self.answers[got["id"]] = got

    def ask(self, **question):
        self.last += 1
        try:
            self.process.stdin.write(json.dumps(dict(question, id=self.last)) + "\n")
            self.process.stdin.flush()
        except (OSError, ValueError):
            self.answers[self.last] = {"way": [], "end": "failed", "why": "the planner has ended"}
        return self.last

    def got(self, number):
        return self.answers.pop(number, None)

    def ahead(self, structures):
        """With a grid folder, build missing grids in a low-priority process with four workers.
        A large grid can take a minute.
        If memory is short or that process is busy, leave the request for a later call.
        Once requested, a structure stays in requested_ahead even if its process fails."""
        wanted = [st for st in structures if st not in self.requested_ahead]
        if not self.kept or not wanted:
            return
        if self.laying is not None and self.laying.poll() is None:
            return
        if memory_free() < AHEAD_FREE:
            return
        self.requested_ahead.update(wanted)
        self.laying = subprocess.Popen(self.command + ["--run", str(os.getpid()), "--lay", ",".join(map(str, wanted))],
                                       stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL)

    def close(self):
        if self.laying is not None and self.laying.poll() is None:
            self.laying.terminate()
        try:
            self.process.stdin.close()
        except OSError:
            pass
