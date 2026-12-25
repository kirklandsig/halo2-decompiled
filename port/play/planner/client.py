"""The driver's end of the planner: questions go to a process of its own (serve.py), so that the
search holds nobody up."""
import json
import os
import subprocess
import sys
import threading

from planner import GRIDS, HERE

AHEAD_FREE = 16         # GB of memory that must be free before floors are laid out ahead: the largest structure takes 7


def memory_free():
    """GB of memory that a new process can have, as the system says; 0 where it does not."""
    try:
        with open("/proc/meminfo") as f:
            return next(int(l.split()[1]) for l in f if l.startswith("MemAvailable:")) / 2.0 ** 20
    except (OSError, StopIteration, ValueError, IndexError):
        return 0.0


class Planner:
    """ask() gives a question's number at once, got() its answer once there is one."""

    def __init__(self, folder, volumes, kept=GRIDS):
        self.volumes, self.last, self.answers = volumes, 0, {}
        self.kept, self.before, self.laying = kept, set(), None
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
        """Structures the unit may come to next, laid out before it is there, by a process that gives way to every
        other: a large one takes a minute, and the unit stands for as long as the planner does it. One such process at a
        time, and none where memory is short; what it cannot take now is asked for again."""
        wanted = [st for st in structures if st not in self.before]
        if not self.kept or not wanted or self.laying is not None and self.laying.poll() is None or \
                memory_free() < AHEAD_FREE:
            return
        self.before.update(wanted)
        self.laying = subprocess.Popen(self.command + ["--lay", ",".join(map(str, wanted))], stdin=subprocess.DEVNULL,
                                       stdout=subprocess.DEVNULL)

    def close(self):
        if self.laying is not None and self.laying.poll() is None:
            self.laying.terminate()
        try:
            self.process.stdin.close()
        except OSError:
            pass
