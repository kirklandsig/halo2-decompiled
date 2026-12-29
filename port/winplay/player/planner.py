"""port/winplay/player/planner.py: plan.py in a process of its own, asked for ways over the loaded level's collision mesh and
for what can be seen from a place.

A question is a line of JSON with a number; its answer comes on a line with the same number, some seconds later."""

import json
import os
import subprocess
import sys
import threading

from winplay.image import IMAGE_BASE, read_map, symbol_address
from winplay.paths import HERE

PLAN_SYMBOLS = ("g_loaded_level_section", "g_structure_collision_bsp")     # the loaded structure, and its collision mesh
PLAN_STOP_TIMEOUT = 20          # seconds to allow the planner to exit before killing it


class WayPlanner:
    """The process, started at the first question, once the run's own process is known; a thread reads its answers.
    SOURCE: the file with the Mesh and Ways classes that plan.py works with. MAP_FILE: the linker's map of the program's
    image, not a map of the game. WATCHER: the run's Watcher."""

    def __init__(self, source, map_file, watcher):
        self.source, self.map_file, self.watcher = source, map_file, watcher
        self.proc, self.answers, self.asked, self.problem = None, [], 0, None

    def start(self):
        """Start the planner and return True if the initial request goes through.
        Open the game's memory for reading here and pass the file descriptor to the planner.
        The host may allow only the game's parent to open it."""
        w = self.watcher
        if self.problem is not None or w is None or w.mem is None or w.pid is None:
            return False
        rows = read_map(self.map_file)[0]
        symbols = dict((n, symbol_address(rows, n)) for n in PLAN_SYMBOLS)
        if None in symbols.values():
            self.problem = "the image's map lacks %s" % ", ".join(n for n, a in sorted(symbols.items()) if a is None)
            return False
        try:
            memory = os.open("/proc/%d/mem" % w.pid, os.O_RDONLY)
        except OSError as e:
            self.problem = "the run's memory cannot be opened (%s)" % e.strerror
            return False
        try:
            self.proc = subprocess.Popen([sys.executable, os.path.join(HERE, "plan.py"), self.source], stdin=subprocess.PIPE,
                                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, pass_fds=(memory,))
        finally:
            os.close(memory)
        threading.Thread(target=self._read, args=(self.proc,), daemon=True).start()
        self._write({"file": memory, "moved": w.base - IMAGE_BASE, "symbols": symbols})
        return self.problem is None

    def _read(self, proc):
        for line in proc.stdout:
            try:
                self.answers.append(json.loads(line))
            except ValueError:
                pass

    def _write(self, what):
        try:
            self.proc.stdin.write((json.dumps(what) + "\n").encode())
            self.proc.stdin.flush()
        except (OSError, ValueError) as e:
            self.problem = "the planner's process is gone (%s)" % type(e).__name__

    def ask(self, request):
        """The question's number, or None when none can be asked."""
        if self.proc is None and not self.start():
            return None
        self.asked += 1
        self._write(dict(request, id=self.asked))
        return self.asked if self.problem is None else None

    def answer(self, number):
        """The answer to question NUMBER, or None."""
        return next((a for a in self.answers if a.get("id") == number), None)

    def take(self, number):
        """Remove and return the answer to question NUMBER, or return None if it is unavailable."""
        got = self.answer(number)
        if got is not None:
            self.answers.remove(got)
        return got

    def close(self):
        if self.proc is not None and self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(PLAN_STOP_TIMEOUT)
            except subprocess.TimeoutExpired:
                self.proc.kill()
